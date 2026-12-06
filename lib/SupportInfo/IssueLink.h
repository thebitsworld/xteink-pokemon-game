#pragma once

// The About page's "Report an issue" QR code (xteink-pokemon): a link that opens a new GitHub issue for this firmware
// with the version and the device already in its title and text. Nothing is sent from the reader - the phone that
// scans it opens the page, and the issue text asks the user to attach the support file they export to the card.

#include <string>

namespace issue_link {

// RFC 3986 percent-encoding for a query value: unreserved characters stay, everything else (UTF-8 bytes included)
// becomes %XX.
inline std::string encode(const std::string& text) {
  static const char hex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(text.size() * 3);
  for (const char ch : text) {
    const auto c = static_cast<unsigned char>(ch);
    const bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
                            c == '_' || c == '.' || c == '~';
    if (unreserved) {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 0x0F];
    }
  }
  return out;
}

// https://github.com/<repo>/issues/new?title=...&body=... ; `repo` is "owner/name". Empty fields read "unknown".
inline std::string newIssueUrl(const char* repo, const char* version, const char* gitSha, const char* deviceType,
                               const char* device, const char* supportFile) {
  auto field = [](const char* s) { return std::string(s && s[0] ? s : "unknown"); };
  const std::string title = "[" + field(deviceType) + " " + field(version) + "] ";
  std::string body;
  body += "**Firmware:** " + field(version) + " (" + field(gitSha) + ")\n";
  body += "**Device:** " + field(device) + " (" + field(deviceType) + ")\n\n";
  body += "**What happened:**\n\n\n";
  body += "**Steps to reproduce:**\n\n\n";
  body += "Support file: on the reader, Settings > System > About > Export saves " + field(supportFile) +
          " to the SD card. Attach it here if you can (drag it into this box).\n";
  return "https://github.com/" + field(repo) + "/issues/new?title=" + encode(title) + "&body=" + encode(body);
}

}  // namespace issue_link
