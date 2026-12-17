#pragma once

class ZipFileStreamReader {};
// Epub keeps a std::unique_ptr<ZipFile> (PLAN 163): the stubbed constructor and destructor need a complete type.
class ZipFile {};
