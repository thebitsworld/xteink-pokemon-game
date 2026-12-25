#pragma once

#include <FsHelpers.h>

#include <string>
#include <utility>

namespace LinkAnchor {

// Looks up the fragment of a link: first as it is written, since an id may hold a '%', then percent-decoded
// (href="#ch%C3%BA1" means id="chú1"). `lookup` returns something that is false when it found nothing.
template <typename Lookup>
auto find(const std::string& fragment, Lookup&& lookup) -> decltype(lookup(fragment)) {
  auto result = lookup(fragment);
  if (result || fragment.find('%') == std::string::npos) return result;
  const std::string decoded = FsHelpers::decodeUriEscapes(fragment);
  return decoded == fragment ? std::move(result) : lookup(decoded);
}

}  // namespace LinkAnchor
