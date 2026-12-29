#pragma once

#include <ContentProtection.h>

class ZipFile;

namespace freeink {
namespace content {

// openProtectedBook(epubPath, err) looking for the encryption manifest through `zip`, the caller's ZipFile of the same
// book: every open reads the whole ZIP directory for it, and a `zip` with a ZipDirectoryCache keeps that read.
std::unique_ptr<ContentDecryptor> openProtectedBook(const std::string& epubPath, std::string& err, ZipFile& zip);

}  // namespace content
}  // namespace freeink
