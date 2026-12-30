// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/json/json_writer.h"
#include "base/memory/ref_counted.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/third_party/icu/icu_utf.h"
#include "base/time/time.h"
#include "chrome/browser/munkin/agents/agent_log.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "components/content_extraction/content/browser/inner_text.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"

namespace munkin {

namespace {

constexpr base::TimeDelta kMaxTimeToRead = base::Seconds(5);
constexpr base::TimeDelta kTimeBetweenUses = base::Minutes(1);
constexpr int kDefaultMaxChars = 10'000;

using TextCallback = base::OnceCallback<void(std::optional<std::string>)>;
using SharedTextCallback = base::RefCountedData<TextCallback>;

void RunOnce(const scoped_refptr<SharedTextCallback>& callback,
             std::optional<std::string> text) {
  if (callback->data) {
    std::move(callback->data).Run(std::move(text));
  }
}

// Runs `callback` with the text of the page that `frame` shows, or with no
// value if it takes too long.
void ReadFrame(content::RenderFrameHost* frame, TextCallback callback) {
  const auto on_read = base::BindRepeating(
      &RunOnce, base::MakeRefCounted<SharedTextCallback>(std::move(callback)));
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(on_read, std::nullopt), kMaxTimeToRead);
  content_extraction::GetInnerText(
      *frame, /*node_id=*/std::nullopt,
      base::BindOnce(
          [](std::unique_ptr<content_extraction::InnerTextResult> result) {
            return result ? std::make_optional(std::move(result->inner_text))
                          : std::nullopt;
          })
          .Then(on_read));
}

std::string ToJson(base::ValueView value) {
  return base::WriteJson(value).value_or(std::string());
}

std::string GetTabId(int id) {
  return base::StrCat({"t", base::NumberToString(id)});
}

std::string_view GetAccessName(SpaceAccess access) {
  return access == SpaceAccess::kAct ? "act" : "read";
}

}  // namespace

class Agent::Answer {
 public:
  Answer(base::WeakPtr<AgentsService> service,
         AgentLogEntry entry,
         CallToolCallback callback)
      : service_(std::move(service)),
        entry_(std::move(entry)),
        callback_(std::move(callback)) {}
  Answer(Answer&&) = default;
  ~Answer() = default;

  void SetPlace(const std::string& space, const GURL& url) {
    entry_.space = space;
    entry_.site = url.host();
  }

  void Succeed(std::vector<std::string> texts) {
    Finish(/*is_error=*/false, std::move(texts));
  }
  // `message` is for the AI, and says what it can do about it.
  void Fail(std::string_view code, std::string_view message) {
    entry_.error = std::string(code);
    Finish(/*is_error=*/true, {base::StrCat({code, ": ", message})});
  }

 private:
  void Finish(bool is_error, std::vector<std::string> texts) {
    if (service_) {
      service_->log().Add(std::move(entry_));
    }
    std::move(callback_).Run(
        mojom::ToolResult::New(is_error, std::move(texts)));
  }

  base::WeakPtr<AgentsService> service_;
  AgentLogEntry entry_;
  CallToolCallback callback_;
};

Agent::Agent(AgentsService* service,
             std::string program,
             std::string profile,
             std::string client)
    : service_(*service),
      program_(std::move(program)),
      profile_(std::move(profile)),
      client_(std::move(client)) {}

Agent::~Agent() = default;

mojo::PendingRemote<mojom::AgentHost> Agent::Bind(
    base::OnceClosure on_disconnect) {
  mojo::PendingRemote<mojom::AgentHost> remote =
      receiver_.BindNewPipeAndPassRemote();
  receiver_.set_disconnect_handler(std::move(on_disconnect));
  return remote;
}

const AgentProfile* Agent::GetProfile() const {
  const AgentSettings& settings = service_->settings();
  const AuthorizedProgram* const program = settings.FindProgram(program_);
  if (!settings.is_on() || !program) {
    return nullptr;
  }
  if (profile_.empty() || profile_ == program->profile) {
    return settings.FindProfile(program->profile);
  }
  return std::ranges::contains(program->other_profiles, profile_)
             ? settings.FindProfile(profile_)
             : nullptr;
}

void Agent::CallTool(const std::string& tool,
                     base::DictValue arguments,
                     CallToolCallback callback) {
  AgentSettings& settings = service_->settings();
  const AgentProfile* const profile = GetProfile();
  const AuthorizedProgram* const program = settings.FindProgram(program_);
  const base::Time now = base::Time::Now();
  AgentLogEntry entry;
  entry.time = now;
  entry.program = program ? program->name : std::string();
  entry.profile = profile ? profile->name : std::string();
  entry.tool = tool;
  Answer answer(service_->GetWeakPtr(), std::move(entry), std::move(callback));
  if (!profile) {
    answer.Fail("not_authorized",
                "The person has changed what this program can do in Munkin.");
    return;
  }
  if (now - program->last_used > kTimeBetweenUses) {
    settings.SetUsed(program_, now);
  }

  if (tool == "spaces_list") {
    ListSpaces(*profile, std::move(answer));
  } else if (tool == "tabs_list") {
    ListTabs(*profile, arguments, std::move(answer));
  } else if (tool == "page_text") {
    ReadText(*profile, arguments, std::move(answer));
  } else {
    answer.Fail("unknown_tool", "Munkin doesn't have this tool.");
  }
}

void Agent::ListSpaces(const AgentProfile& profile, Answer answer) {
  const std::vector<AgentTab> tabs = GetAgentTabs(
      service_->profile(), profile, service_->settings().blocked_sites());
  const SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(service_->profile());
  base::ListValue list;
  for (size_t i = 0; spaces && i < spaces->spaces().size(); ++i) {
    const std::string& id = spaces->spaces()[i].id;
    const auto permissions = profile.spaces.find(id);
    if (permissions == profile.spaces.end() ||
        permissions->second.access == SpaceAccess::kNone) {
      continue;
    }
    base::ListValue sites;
    for (const std::string& site : permissions->second.allowed_sites) {
      sites.Append(site);
    }
    const auto count = std::ranges::count_if(tabs, [&](const AgentTab& tab) {
      return tab.space.empty() || tab.space == id;
    });
    list.Append(
        base::DictValue()
            .Set("id", id)
            .Set("name", spaces->GetDisplayName(i))
            .Set("access", GetAccessName(permissions->second.access))
            .Set("tabs", static_cast<int>(count))
            .Set("allowed_sites", std::move(sites))
            // There's no way to ask the person yet.
            .Set("other_sites", "blocked"));
  }
  answer.Succeed({ToJson(base::DictValue()
                             .Set("profile", profile.name)
                             .Set("spaces", std::move(list)))});
}

void Agent::ListTabs(const AgentProfile& profile,
                     const base::DictValue& arguments,
                     Answer answer) {
  const std::string* const space = arguments.FindString("space");
  if (space) {
    const auto permissions = profile.spaces.find(*space);
    if (permissions == profile.spaces.end() ||
        permissions->second.access == SpaceAccess::kNone) {
      // The same as for one that doesn't exist.
      answer.Fail("unknown_space",
                  "There's no space with this id. Use spaces_list to see the "
                  "ones that you can use.");
      return;
    }
    answer.SetPlace(*space, GURL());
  }
  base::ListValue list;
  for (const AgentTab& tab :
       GetAgentTabs(service_->profile(), profile,
                    service_->settings().blocked_sites())) {
    if (space && !tab.space.empty() && tab.space != *space) {
      continue;
    }
    base::DictValue value =
        base::DictValue().Set("id", GetTabId(tab.tab->GetHandle().raw_value()));
    if (tab.space.empty()) {
      value.Set("pinned_in_all_spaces", true);
    } else {
      value.Set("space", tab.space);
    }
    const bool is_allowed = tab.decision == SiteDecision::kAllowed;
    value.Set("allowed", is_allowed);
    if (is_allowed) {
      value.Set("title", tab.tab->GetContents()->GetTitle());
      value.Set("url", tab.url.spec());
    }
    list.Append(std::move(value));
  }
  answer.Succeed({ToJson(base::DictValue().Set("tabs", std::move(list)))});
}

std::optional<AgentTab> Agent::FindTab(std::string_view id, Answer& answer) {
  int number = 0;
  const AgentProfile* const profile = GetProfile();
  std::optional<AgentTab> tab;
  if (profile && id.starts_with('t') &&
      base::StringToInt(id.substr(1), &number)) {
    tab = FindAgentTab(service_->profile(), *profile,
                       service_->settings().blocked_sites(), number);
  }
  if (!tab) {
    // The same for the ones that it can't know about.
    answer.Fail("page_gone",
                "There's no tab with this id. Use tabs_list to see the ones "
                "that are open.");
    return std::nullopt;
  }
  answer.SetPlace(tab->space, tab->url);
  if (tab->decision != SiteDecision::kAllowed) {
    answer.Fail("site_not_allowed",
                "The person doesn't let you read this site. They can add it to "
                "your agent profile in the settings of Munkin.");
    return std::nullopt;
  }
  return tab;
}

void Agent::ReadText(const AgentProfile& profile,
                     const base::DictValue& arguments,
                     Answer answer) {
  const std::string* const id = arguments.FindString("page");
  const std::optional<AgentTab> tab =
      FindTab(id ? *id : std::string(), answer);
  if (!tab) {
    return;
  }
  content::RenderFrameHost* const frame =
      tab->tab->GetContents()->GetPrimaryMainFrame();
  if (!frame || !frame->IsRenderFrameLive()) {
    answer.Fail("page_asleep",
                "The tab is asleep to save memory. The person has to open it "
                "before you can read it.");
    return;
  }
  ReadFrame(frame,
            base::BindOnce(
                &Agent::OnTextRead, weak_factory_.GetWeakPtr(),
                tab->tab->GetHandle().raw_value(),
                std::max(arguments.FindInt("offset").value_or(0), 0),
                std::max(arguments.FindInt("max_chars").value_or(
                             kDefaultMaxChars),
                         1),
                std::move(answer)));
}

void Agent::OnTextRead(int id,
                       int offset,
                       int max_chars,
                       Answer answer,
                       std::optional<std::string> text) {
  // The tab may be in another page now, or the person may have changed what it
  // can read.
  const std::optional<AgentTab> tab = FindTab(GetTabId(id), answer);
  if (!tab) {
    return;
  }
  if (!text) {
    answer.Fail("timeout", "The page isn't answering. Try again later.");
    return;
  }
  const std::u16string all = base::UTF8ToUTF16(*text);
  const auto to_boundary = [&](size_t position) {
    position = std::min(position, all.size());
    return position > 0 && position < all.size() &&
                   CBU16_IS_TRAIL(all[position])
               ? position - 1
               : position;
  };
  const size_t start = to_boundary(offset);
  size_t end = to_boundary(start + max_chars);
  if (end == start) {
    end = std::min(start + 2, all.size());
  }
  base::DictValue about =
      base::DictValue()
          .Set("page", GetTabId(id))
          .Set("title", tab->tab->GetContents()->GetTitle())
          .Set("url", tab->url.spec())
          .Set("total_chars", static_cast<int>(all.size()))
          .Set("offset", static_cast<int>(start));
  about.Set("next_offset", end < all.size()
                               ? base::Value(static_cast<int>(end))
                               : base::Value());
  answer.Succeed(
      {ToJson(about), base::UTF16ToUTF8(all.substr(start, end - start))});
}

}  // namespace munkin
