// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/common/munkin/agent_key.h"

#include <algorithm>
#include <array>

#include "base/base64url.h"
#include "base/rand_util.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "build/build_config.h"

#if BUILDFLAG(IS_WIN)
#include "base/strings/utf_string_conversions.h"
#endif

namespace munkin {

namespace {

constexpr size_t kChannelBytes = 8;
constexpr size_t kSecretBytes = 32;
// Of the base64url text of the secret, which has no padding.
constexpr size_t kSecretLength = 43;

}  // namespace

// static
std::optional<AgentKey> AgentKey::Parse(std::string_view text) {
  const size_t dot = text.find('.');
  if (dot == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string_view channel = text.substr(0, dot);
  const std::string_view secret = text.substr(dot + 1);
  if (!IsAgentChannel(channel) || secret.size() != kSecretLength ||
      !std::ranges::all_of(secret, [](char c) {
        return base::IsAsciiAlphaNumeric(c) || c == '-' || c == '_';
      })) {
    return std::nullopt;
  }
  return AgentKey{.channel = std::string(channel),
                  .secret = std::string(secret)};
}

std::string AgentKey::ToString() const {
  return base::StrCat({channel, ".", secret});
}

// static
AgentKey AgentKey::Create(std::string_view channel) {
  std::array<uint8_t, kSecretBytes> bytes;
  base::RandBytes(bytes);
  AgentKey key{.channel = std::string(channel)};
  base::Base64UrlEncode(bytes, base::Base64UrlEncodePolicy::OMIT_PADDING,
                        &key.secret);
  return key;
}

// static
std::string AgentKey::CreateChannel() {
  std::array<uint8_t, kChannelBytes> bytes;
  base::RandBytes(bytes);
  return base::HexEncodeLower(bytes);
}

bool IsAgentChannel(std::string_view channel) {
  return channel.size() == kChannelBytes * 2 &&
         std::ranges::all_of(channel, [](char c) {
           return base::IsAsciiDigit(c) || (c >= 'a' && c <= 'f');
         });
}

mojo::NamedPlatformChannel::ServerName GetAgentPipeName(
    std::string_view channel) {
  const std::string name = base::StrCat({"munkin.agents.", channel});
#if BUILDFLAG(IS_WIN)
  return base::ASCIIToWide(name);
#else
  return name;
#endif
}

}  // namespace munkin
