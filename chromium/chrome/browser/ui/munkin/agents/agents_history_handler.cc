// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/agents_history_handler.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/case_conversion.h"
#include "base/i18n/time_formatting.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/agents/step_text.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/grit/generated_resources.h"
#include "content/public/browser/web_ui.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/l10n/time_format.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace munkin {

namespace {

// How long after they do something the page knows.
constexpr base::TimeDelta kTimeToTellActivity = base::Seconds(1);

// How many names there are at most in a sentence.
constexpr size_t kManyNames = 5;

constexpr std::u16string_view kSeparator = u" \u00b7 ";

// The error of what had to wait for the answer of the person. After it, the
// program tries again.
constexpr std::string_view kPending = "pending_approval";

GURL GetUrlOf(const std::string& host) {
  return GURL(base::StrCat({url::kHttpsScheme, "://", host}));
}

bool IsQuestion(const AgentLogEntry& entry) {
  return entry.tool.starts_with(kAsked);
}

// Each run has a different one, which doesn't change while it goes on.
std::string GetId(const AgentRun& run) {
  const AgentLogEntry& first = run.entries.front();
  return base::StrCat(
      {first.agent, "-",
       base::NumberToString(first.time.InMillisecondsSinceUnixEpoch())});
}

// The ones to show. What waited for an answer that came later is there again,
// after the question.
std::vector<const AgentLogEntry*> GetSteps(const AgentRun& run) {
  std::vector<const AgentLogEntry*> steps;
  std::set<std::string_view> asked;
  for (auto entry = run.entries.rbegin(); entry != run.entries.rend();
       ++entry) {
    if (IsQuestion(*entry)) {
      asked.insert(entry->site);
    } else if (entry->error == kPending &&
               (entry->site.empty() ? !asked.empty()
                                    : asked.contains(entry->site))) {
      continue;
    }
    steps.push_back(&*entry);
  }
  std::ranges::reverse(steps);
  return steps;
}

// What the page has to stand out of a step.
std::string_view GetKind(const AgentLogEntry& entry) {
  if (IsQuestion(entry) || entry.error == kPending) {
    return "question";
  }
  if (!entry.error.empty()) {
    return "failure";
  }
  return entry.tool == "upload_file" ? "file" : std::string_view();
}

struct Counts {
  void Add(const AgentLogEntry& entry) {
    const std::string_view kind = GetKind(entry);
    ++steps;
    questions += kind == "question";
    failures += kind == "failure";
    files +=
        kind == "file" || (entry.tool == "ask_download" &&
                           entry.detail != "no" && entry.detail != "never");
  }

  int steps = 0;
  int questions = 0;
  int failures = 0;
  int files = 0;
};

// Returns how many there are, or empty if there are none.
std::u16string Count(int message, int count) {
  return count ? l10n_util::GetPluralStringFUTF16(message, count)
               : std::u16string();
}

std::u16string Join(std::vector<std::u16string> texts) {
  std::erase(texts, std::u16string());
  return base::JoinString(texts, kSeparator);
}

std::u16string GetDay(base::Time time, base::Time today) {
  const std::u16string day = ui::TimeFormat::RelativeDate(time, today);
  return day.empty() ? base::TimeFormatFriendlyDate(time) : day;
}

// Returns the day to put it in the middle of a sentence.
std::u16string GetShortDay(base::Time time, base::Time today) {
  const std::u16string day = ui::TimeFormat::RelativeDate(time, today);
  return day.empty() ? base::TimeFormatShortDate(time)
                     : base::i18n::ToLower(day);
}

std::u16string GetTimes(const AgentRun& run) {
  const std::u16string start =
      base::TimeFormatTimeOfDay(run.entries.front().time);
  const std::u16string end = base::TimeFormatTimeOfDay(run.entries.back().time);
  return start == end ? start : base::StrCat({start, u" \u2013 ", end});
}

// Some of the names, when there are too many of them.
std::u16string JoinNames(std::vector<std::u16string> names) {
  if (names.size() > kManyNames) {
    names.resize(kManyNames);
    names.back() += u"\u2026";
  }
  return base::JoinString(names, u", ");
}

// A site in a space, with the name that it has in the lists.
struct Place {
  friend auto operator<=>(const Place&, const Place&) = default;

  std::string GetId() const { return base::StrCat({site, "|", space}); }

  std::string site;
  std::string space;
};

Place GetPlace(const AgentLogEntry& entry) {
  return entry.site.empty()
             ? Place()
             : Place(GetAgentSiteOf(GetUrlOf(entry.site)), entry.space);
}

// Tells the page about the sites as they are now.
class SiteDescriber {
 public:
  explicit SiteDescriber(AgentsService& service)
      : settings_(service.settings()),
        spaces_(SpacesServiceFactory::GetForProfile(service.profile())) {}

  // `profile` is the name of the one that the agent had.
  base::DictValue Describe(const Place& place,
                           const std::string& host,
                           const std::string& profile,
                           std::u16string_view summary) const {
    const GURL url = GetUrlOf(host);
    const AgentProfile* const found = settings_->FindProfileByName(profile);
    bool can_go = false;
    bool is_allowed = false;
    bool is_blocked = false;
    // The ones of the lists that decide about it.
    std::set<std::string> rules;
    const auto find = [&](const std::vector<std::string>& sites) {
      const size_t before = rules.size();
      std::ranges::copy_if(
          sites, std::inserter(rules, rules.end()),
          [&](const std::string& site) { return MatchesAgentSite(site, url); });
      return rules.size() > before;
    };
    const bool is_blocked_everywhere = find(settings_->blocked_sites());
    if (found) {
      for (const auto& [id, permissions] : found->spaces) {
        if (permissions.access != SpaceAccess::kNone &&
            (place.space.empty() || place.space == id)) {
          can_go = true;
          is_allowed |= find(permissions.allowed_sites);
          is_blocked |= find(permissions.blocked_sites);
        }
      }
    }
    std::vector<std::u16string> labels;
    std::ranges::transform(rules, std::back_inserter(labels),
                           &GetAgentSiteForDisplay);
    return base::DictValue()
        .Set("place", place.GetId())
        .Set("host", host)
        .Set("label", GetAgentSiteForDisplay(place.site))
        .Set("space", place.space)
        .Set("spaceName", GetSpaceName(place.space))
        .Set("profile", profile)
        .Set("canGo", can_go)
        .Set("state", is_blocked_everywhere ? "everywhere"
                      : is_blocked          ? "blocked"
                      : is_allowed          ? "allowed"
                                            : "")
        .Set("rules", JoinNames(std::move(labels)))
        .Set("summary", summary);
  }

 private:
  std::u16string GetSpaceName(const std::string& id) const {
    if (id.empty() || !spaces_) {
      return std::u16string();
    }
    const std::optional<size_t> index = spaces_->GetIndex(id);
    return index
               ? spaces_->GetDisplayName(*index)
               : l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_SPACE_GONE);
  }

  const raw_ref<AgentSettings> settings_;
  const raw_ptr<const SpacesService> spaces_;
};

// Returns the names of the agents that are working now.
std::set<std::string> GetWorking(AgentsService& service) {
  std::set<std::string> working;
  for (const auto& agent : service.agents()) {
    if (agent->IsWorking()) {
      working.insert(agent->log_id());
    }
  }
  return working;
}

std::u16string GetPlacesText(const std::vector<std::u16string>& names,
                             size_t places) {
  return names.size() < 2
             ? JoinNames(names)
             : l10n_util::GetStringFUTF16(
                   IDS_MUNKIN_AGENTS_WATCH_PLACES,
                   Count(IDS_MUNKIN_AGENTS_WATCH_COUNT_SITES, places),
                   JoinNames(names));
}

base::DictValue DescribeRun(const AgentRun& run,
                            bool is_working,
                            base::Time today) {
  Counts counts;
  std::vector<Place> places;
  std::vector<std::u16string> names;
  for (const AgentLogEntry* const entry : GetSteps(run)) {
    counts.Add(*entry);
    Place place = GetPlace(*entry);
    if (place.site.empty() || std::ranges::contains(places, place)) {
      continue;
    }
    std::u16string name = GetAgentSiteForDisplay(place.site);
    if (!std::ranges::contains(names, name)) {
      names.push_back(std::move(name));
    }
    places.push_back(std::move(place));
  }
  base::ListValue ids;
  for (const Place& place : places) {
    ids.Append(place.GetId());
  }
  const AgentLogEntry& first = run.entries.front();
  return base::DictValue()
      .Set("id", GetId(run))
      .Set("program", first.program)
      .Set("profile", first.profile)
      .Set("day", GetDay(first.time, today))
      .Set("time", GetTimes(run))
      .Set("isWorking", is_working)
      .Set("summary",
           Join({Count(IDS_MUNKIN_AGENTS_WATCH_COUNT_STEPS, counts.steps),
                 GetPlacesText(names, places.size())}))
      .Set("failures",
           Count(IDS_MUNKIN_AGENTS_WATCH_COUNT_FAILURES, counts.failures))
      .Set("questions",
           Count(IDS_MUNKIN_AGENTS_WATCH_COUNT_QUESTIONS, counts.questions))
      .Set("files", Count(IDS_MUNKIN_AGENTS_WATCH_COUNT_FILES, counts.files))
      .Set("places", std::move(ids));
}

// Returns where the agents have been in all the runs, from where they have been
// more times.
base::ListValue DescribeSites(const std::vector<AgentRun>& runs,
                              const SiteDescriber& describer,
                              base::Time today) {
  struct Visits {
    Place place;
    std::string profile;
    std::string host;
    base::Time last;
    int times = 0;
  };
  std::vector<Visits> all;
  std::map<std::pair<Place, std::string>, size_t> indexes;
  std::map<Place, int> profiles;
  // The last one is the first.
  for (const AgentRun& run : runs) {
    const std::string& profile = run.entries.front().profile;
    std::set<Place> visited;
    for (const AgentLogEntry* const entry : GetSteps(run)) {
      const Place place = GetPlace(*entry);
      if (place.site.empty() || !visited.insert(place).second) {
        continue;
      }
      const auto [index, is_new] =
          indexes.try_emplace({place, profile}, all.size());
      if (is_new) {
        all.emplace_back(place, profile, entry->site, run.entries.back().time);
        ++profiles[place];
      }
      ++all[index->second].times;
    }
  }
  std::ranges::stable_sort(all, std::ranges::greater(), &Visits::times);

  base::ListValue sites;
  for (const Visits& each : all) {
    const std::u16string times = l10n_util::GetStringFUTF16(
        IDS_MUNKIN_AGENTS_WATCH_LAST,
        Count(IDS_MUNKIN_AGENTS_WATCH_COUNT_TIMES, each.times),
        GetShortDay(each.last, today));
    // Otherwise, there would be two that look the same.
    const std::u16string profile =
        profiles[each.place] > 1
            ? l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_WATCH_AS,
                                         base::UTF8ToUTF16(each.profile))
            : std::u16string();
    sites.Append(describer.Describe(each.place, each.host, each.profile,
                                    Join({profile, times})));
  }
  return sites;
}

}  // namespace

AgentsHistoryHandler::Lists::Lists() = default;
AgentsHistoryHandler::Lists::Lists(Lists&&) = default;
AgentsHistoryHandler::Lists& AgentsHistoryHandler::Lists::operator=(Lists&&) =
    default;
AgentsHistoryHandler::Lists::~Lists() = default;

AgentsHistoryHandler::AgentsHistoryHandler(AgentsService* service)
    : service_(*service) {}

AgentsHistoryHandler::~AgentsHistoryHandler() = default;

void AgentsHistoryHandler::RegisterMessages() {
  const auto add =
      [&](std::string_view name,
          void (AgentsHistoryHandler::*method)(const base::ListValue&)) {
        web_ui()->RegisterMessageCallback(
            name, base::BindRepeating(method, base::Unretained(this)));
      };
  add("getAgentRuns", &AgentsHistoryHandler::GetRuns);
  add("getAgentRun", &AgentsHistoryHandler::GetRun);
  add("deleteAgentRuns", &AgentsHistoryHandler::DeleteRuns);
  add("changeAgentSites", &AgentsHistoryHandler::ChangeSites);
  add("undoAgentSites", &AgentsHistoryHandler::UndoSites);
}

void AgentsHistoryHandler::OnJavascriptAllowed() {
  activity_subscription_ = service_->RegisterActivity(base::BindRepeating(
      [](AgentsHistoryHandler* handler) {
        if (!handler->activity_timer_.IsRunning()) {
          handler->activity_timer_.Start(
              FROM_HERE, kTimeToTellActivity,
              base::BindOnce(
                  [](AgentsHistoryHandler* handler) {
                    handler->FireWebUIListener("agents-worked");
                  },
                  base::Unretained(handler)));
        }
      },
      base::Unretained(this)));
}

void AgentsHistoryHandler::OnJavascriptDisallowed() {
  activity_subscription_ = {};
  activity_timer_.Stop();
  weak_factory_.InvalidateWeakPtrs();
}

void AgentsHistoryHandler::GetRuns(const base::ListValue& args) {
  AllowJavascript();
  service_->log().Read(base::BindOnce(&AgentsHistoryHandler::OnRuns,
                                      weak_factory_.GetWeakPtr(),
                                      args[0].GetString()));
}

void AgentsHistoryHandler::OnRuns(const std::string& callback,
                                  std::vector<AgentRun> runs) {
  const base::Time today = base::Time::Now().LocalMidnight();
  std::set<std::string> working = GetWorking(*service_);
  base::ListValue list;
  for (const AgentRun& run : runs) {
    // Only the last one of each agent, which goes first.
    list.Append(
        DescribeRun(run, working.erase(run.entries.front().agent) > 0, today));
  }
  ResolveJavascriptCallback(
      base::Value(callback),
      base::DictValue()
          .Set("runs", std::move(list))
          .Set("sites", DescribeSites(runs, SiteDescriber(*service_), today)));
}

void AgentsHistoryHandler::GetRun(const base::ListValue& args) {
  AllowJavascript();
  service_->log().Read(
      base::BindOnce(&AgentsHistoryHandler::OnRun, weak_factory_.GetWeakPtr(),
                     args[0].GetString(), args[1].GetString()));
}

void AgentsHistoryHandler::OnRun(const std::string& callback,
                                 const std::string& id,
                                 std::vector<AgentRun> runs) {
  const auto run = std::ranges::find(runs, id, &GetId);
  if (run == runs.end()) {
    ResolveJavascriptCallback(base::Value(callback), base::Value());
    return;
  }
  const AgentLogEntry& first = run->entries.front();
  const base::Time last = run->entries.back().time;
  const bool is_last =
      std::ranges::none_of(runs.begin(), run, [&](const AgentRun& each) {
        return each.entries.front().agent == first.agent;
      });

  struct Visit {
    Place place;
    std::string host;
    Counts counts;
  };
  std::vector<Visit> visits;
  base::ListValue steps;
  for (const AgentLogEntry* const entry : GetSteps(*run)) {
    const Place place = GetPlace(*entry);
    if (!place.site.empty()) {
      auto visit = std::ranges::find(visits, place, &Visit::place);
      if (visit == visits.end()) {
        visits.emplace_back(place, entry->site);
        visit = visits.end() - 1;
      }
      visit->counts.Add(*entry);
    }
    steps.Append(
        base::DictValue()
            .Set("time", base::TimeFormatTimeOfDay(entry->time))
            .Set("text", DescribeStep(*entry))
            .Set("result", GetStepResult(*entry))
            .Set("error", GetStepError(*entry))
            .Set("kind", GetKind(*entry))
            .Set("place", place.site.empty() ? std::string() : place.GetId()));
  }

  const SiteDescriber describer(*service_);
  base::ListValue sites;
  for (const Visit& each : visits) {
    sites.Append(describer.Describe(
        each.place, each.host, first.profile,
        Join({Count(IDS_MUNKIN_AGENTS_WATCH_COUNT_STEPS, each.counts.steps),
              Count(IDS_MUNKIN_AGENTS_WATCH_COUNT_QUESTIONS,
                    each.counts.questions),
              Count(IDS_MUNKIN_AGENTS_WATCH_COUNT_FAILURES,
                    each.counts.failures)})));
  }

  const std::u16string day =
      GetDay(first.time, base::Time::Now().LocalMidnight());
  const base::TimeDelta duration = last - first.time;
  ResolveJavascriptCallback(
      base::Value(callback),
      base::DictValue()
          .Set("program", first.program)
          .Set("profile", first.profile)
          .Set("hasProfile",
               !!service_->settings().FindProfileByName(first.profile))
          .Set("time",
               Join({base::StrCat({day, u", ", GetTimes(*run)}),
                     duration < base::Minutes(1)
                         ? std::u16string()
                         : ui::TimeFormat::Simple(
                               ui::TimeFormat::FORMAT_DURATION,
                               ui::TimeFormat::LENGTH_SHORT, duration)}))
          .Set("isWorking",
               is_last && GetWorking(*service_).contains(first.agent))
          .Set("steps", std::move(steps))
          .Set("sites", std::move(sites)));
}

void AgentsHistoryHandler::DeleteRuns(const base::ListValue& args) {
  service_->log().Delete(args[1].GetString(),
                         base::BindOnce(
                             [](base::WeakPtr<AgentsHistoryHandler> handler,
                                const std::string& callback) {
                               if (handler) {
                                 handler->ResolveJavascriptCallback(
                                     base::Value(callback), true);
                               }
                             },
                             weak_factory_.GetWeakPtr(), args[0].GetString()));
}

void AgentsHistoryHandler::ChangeSites(const base::ListValue& args) {
  AgentSettings& settings = service_->settings();
  const base::ListValue& sites = args[1].GetList();
  const std::string& state = args[2].GetString();
  before_ = CopyLists();

  std::vector<std::u16string> changed;
  std::vector<std::u16string> refused;
  std::set<std::string> profiles;
  for (const base::Value& site : sites) {
    const base::DictValue& dict = site.GetDict();
    const GURL url = GetUrlOf(*dict.FindString("host"));
    const std::string& space = *dict.FindString("space");
    const std::string& profile = *dict.FindString("profile");
    const AgentProfile* const found = settings.FindProfileByName(profile);
    const std::string id = found ? found->id : std::string();
    bool could = true;
    if (state == "everywhere") {
      settings.BlockSiteEverywhere(url);
    } else if (state.empty()) {
      settings.ForgetSite(id, space, url);
    } else {
      could = settings.AddSite(id, space, url,
                               /*is_allowed=*/state == "allowed");
      profiles.insert(profile);
    }
    (could ? changed : refused)
        .push_back(GetAgentSiteForDisplay(GetAgentSiteOf(url)));
  }
  after_ = CopyLists();

  std::u16string message;
  if (!changed.empty()) {
    const std::u16string names =
        changed.size() == 1
            ? (state.empty()
                   ? base::UTF8ToUTF16(*sites[0].GetDict().FindString("rules"))
                   : changed[0])
            : Count(IDS_MUNKIN_AGENTS_WATCH_COUNT_SITES, changed.size());
    if (state == "everywhere") {
      message = l10n_util::GetStringFUTF16(
          IDS_MUNKIN_AGENTS_HISTORY_BLOCKED_EVERYWHERE, names);
    } else if (state.empty()) {
      message =
          l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_HISTORY_REMOVED, names);
    } else if (profiles.size() == 1) {
      message = l10n_util::GetStringFUTF16(
          state == "allowed" ? IDS_MUNKIN_AGENTS_HISTORY_ALLOWED
                             : IDS_MUNKIN_AGENTS_HISTORY_BLOCKED,
          base::UTF8ToUTF16(*profiles.begin()), names);
    } else {
      message = l10n_util::GetStringFUTF16(
          state == "allowed" ? IDS_MUNKIN_AGENTS_HISTORY_ALLOWED_EACH
                             : IDS_MUNKIN_AGENTS_HISTORY_BLOCKED_EACH,
          names);
    }
  }
  if (!refused.empty()) {
    const std::u16string rest =
        sites.size() == 1
            ? l10n_util::GetStringFUTF16(
                  IDS_MUNKIN_AGENTS_HISTORY_STILL_BLOCKED, refused[0])
            : l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_HISTORY_NOT_CHANGED,
                                         JoinNames(std::move(refused)));
    message = message.empty() ? rest : base::StrCat({message, u" ", rest});
  }
  ResolveJavascriptCallback(args[0], base::DictValue()
                                         .Set("message", message)
                                         .Set("canUndo", before_ != after_));
}

void AgentsHistoryHandler::UndoSites(const base::ListValue& args) {
  // Otherwise, it would take back what has been changed later too.
  const bool could = CopyLists() == after_;
  if (could) {
    AgentSettings& settings = service_->settings();
    for (const AgentProfile& profile : before_.profiles) {
      if (!std::ranges::contains(after_.profiles, profile)) {
        settings.SaveProfile(profile);
      }
    }
    if (before_.blocked_sites != after_.blocked_sites) {
      settings.SetBlockedSites(before_.blocked_sites);
    }
    after_ = CopyLists();
  }
  ResolveJavascriptCallback(args[0], could);
}

AgentsHistoryHandler::Lists AgentsHistoryHandler::CopyLists() const {
  Lists lists;
  lists.profiles = service_->settings().profiles();
  lists.blocked_sites = service_->settings().blocked_sites();
  return lists;
}

}  // namespace munkin
