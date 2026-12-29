#ifdef SIMULATOR
#include "FileMoveSmokeTest.h"

#include <Epub.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cstdlib>
#include <string>
#include <thread>

#include "BookmarkStore.h"
#include "ClippingStore.h"
#include "CrossPointState.h"
#include "RecentBooksStore.h"
#include "SimulatorNetworkPorts.h"
#include "network/CrossPointWebServer.h"

// Books moved by a computer, over real requests to the reader's own web server (PLAN 244): the reading position,
// bookmarks, clippings, statistics and the Recents entry must follow the book.
struct FileMoveSmokeTest {
  static inline std::unique_ptr<CrossPointWebServer> server;

  static void require(const bool ok, const std::string& message) {
    if (ok) return;
    LOG_ERR("SMOKE", "File moves: %s", message.c_str());
    std::_Exit(2);
  }

  // Sends one request while this thread serves it; returns the status code.
  static int request(const std::string& head, const std::string& body = "") {
    std::atomic<int> status{0};
    std::thread client([&] {
      const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
      sockaddr_in address{};
      address.sin_family = AF_INET;
      address.sin_port = htons(static_cast<uint16_t>(crosspoint_simulator::httpPort()));
      address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
      std::string reply;
      if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
        const std::string all = head + "Host: localhost\r\nContent-Length: " + std::to_string(body.size()) +
                                "\r\nConnection: close\r\n\r\n" + body;
        ::send(fd, all.data(), all.size(), MSG_NOSIGNAL);
        char buffer[512];
        for (ssize_t n; (n = ::recv(fd, buffer, sizeof(buffer), 0)) > 0;) reply.append(buffer, n);
      }
      ::close(fd);
      status = reply.size() > 12 ? std::atoi(reply.c_str() + 9) : -1;
    });
    for (int i = 0; status == 0 && i < 10000; ++i) {
      server->handleClient();
      delay(1);
    }
    client.join();
    return status;
  }
  static int webMove(const std::string& path, const std::string& folder) {
    return request("POST /move HTTP/1.1\r\nContent-Type: application/x-www-form-urlencoded\r\n",
                   "path=" + path + "&dest=" + folder);
  }
  static int davMove(const std::string& from, const std::string& to, const bool overwrite = true) {
    return request("MOVE " + from + " HTTP/1.1\r\nDestination: http://localhost" + to +
                   "\r\nOverwrite: " + (overwrite ? "T" : "F") + "\r\n");
  }

  static std::string cacheOf(const std::string& book) { return Epub::cachePathForFilePath(book, "/.crosspoint"); }

  // A book somebody has read.
  static void addReadBook(const std::string& path, const std::string& mark) {
    require(Storage.writeFile(path.c_str(), ("book " + mark).c_str()), "write " + path);
    const std::string cache = cacheOf(path);
    require(Storage.ensureDirectoryExists(cache.c_str()), "create a cache folder");
    require(Storage.writeFile((cache + "/progress.bin").c_str(), mark.c_str()), "write a position");
    require(Storage.writeFile((cache + "/stats_v5.bin").c_str(), mark.c_str()), "write statistics");
    BookmarkStore bookmarks;
    require(bookmarks.loadForBook(path, mark, "Author", "epub"), "open bookmarks");
    require(bookmarks.addBookmark(1, 0.5f, 10, "Chapter") == BookmarkStore::AddResult::Added, "add a bookmark");
    bookmarks.saveToFile();
    ClippingStore clippings;
    require(clippings.loadForBook(path, mark, "Author", "epub"), "open clippings");
    require(clippings.addNote(1, 2, 10, "Chapter", "text of " + mark) == ClippingStore::AddResult::Added,
            "add a clipping");
    require(clippings.saveToFile(), "save clippings");
    RECENT_BOOKS.addOrUpdateBook(path, mark, "Author", cache + "/cover.bmp");
  }
  static bool recent(const std::string& path) {
    for (const auto& book : RECENT_BOOKS.getBooks())
      if (book.path == path) return true;
    return false;
  }
  static bool has(const std::string& path, const bool ok, const char* what) {
    if (!ok) LOG_ERR("SMOKE", "%s: %s is not there", path.c_str(), what);
    return ok;
  }
  static bool hasReadingData(const std::string& path, const std::string& mark) {
    const std::string cache = cacheOf(path);
    BookmarkStore bookmarks;
    ClippingStore clippings;
    std::string text;
    return has(path, Storage.readFile(path.c_str()) == String(("book " + mark).c_str()), "the book") &&
           has(path, Storage.readFile((cache + "/progress.bin").c_str()) == String(mark.c_str()), "the position") &&
           has(path, Storage.readFile((cache + "/stats_v5.bin").c_str()) == String(mark.c_str()), "the statistics") &&
           has(path, bookmarks.loadForBook(path, mark, "Author", "epub") && bookmarks.getBookmarks().size() == 1,
               "the bookmark") &&
           has(path, clippings.loadForBook(path, mark, "Author", "epub") && clippings.readClippingText(0, text) &&
                   text == "text of " + mark,
               "the clipping");
  }
  static bool hasAll(const std::string& path, const std::string& mark) {
    return hasReadingData(path, mark) && has(path, recent(path), "the Recents entry");
  }
  static bool hasNone(const std::string& path) {
    return !Storage.exists(path.c_str()) && !Storage.exists(cacheOf(path).c_str()) &&
           !BookmarkStore::hasStoredStateForFilePath(path, "epub") &&
           !ClippingStore::hasStoredStateForFilePath(path, "epub") && !recent(path);
  }

  static void run() {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("test");
    server = makeUniqueNoThrow<CrossPointWebServer>();
    server->begin();
    require(server->isRunning(), "start the web server");
    for (const char* folder : {"/in", "/out", "/dav"}) Storage.ensureDirectoryExists(folder);

    addReadBook("/in/web.epub", "web");
    APP_STATE.openEpubPath = "/in/web.epub";
    require(webMove("/in/web.epub", "/out") == 200, "web move");
    require(hasAll("/out/web.epub", "web") && hasNone("/in/web.epub"), "web move keeps the reading data");
    require(APP_STATE.openEpubPath == "/out/web.epub", "web move follows the open book");
    require(webMove("/out/web.epub", "/in") == 200 && hasAll("/in/web.epub", "web"), "and back");

    addReadBook("/in/dav.epub", "dav");
    require(davMove("/in/dav.epub", "/dav/renamed.epub") == 201, "WebDAV move");
    require(hasAll("/dav/renamed.epub", "dav") && hasNone("/in/dav.epub"), "WebDAV move keeps the reading data");
    require(davMove("/dav/renamed.epub", "/dav/renamed.zip") == 409, "WebDAV keeps the file type");
    require(hasAll("/dav/renamed.epub", "dav"), "a refused move changes nothing");

    // A book of that name was deleted and left its reading data: two sets cannot share one name.
    addReadBook("/out/taken.epub", "deleted");
    require(Storage.remove("/out/taken.epub"), "delete the book only");
    addReadBook("/in/taken.epub", "moving");
    require(webMove("/in/taken.epub", "/out") == 409, "web move refuses a name with reading data");
    require(davMove("/in/taken.epub", "/out/taken.epub") == 409, "WebDAV refuses it too");
    require(hasAll("/in/taken.epub", "moving"), "the refused book keeps everything");

    // An upload under a temporary name takes the place of a deleted book and its reading data (Recents forgot the
    // deleted book when another one was added).
    require(Storage.writeFile("/out/upload.tmp", "book deleted"), "write an upload");
    require(davMove("/out/upload.tmp", "/out/taken.epub") == 201 && hasReadingData("/out/taken.epub", "deleted"),
            "a temporary upload keeps the reading data of its final name");
    require(Storage.remove("/out/taken.epub") && Storage.writeFile("/out/~new.epub", "book deleted"), "again as EPUB");
    require(davMove("/out/~new.epub", "/out/taken.epub") == 201 && hasReadingData("/out/taken.epub", "deleted"),
            "so does an unread EPUB");

    // Replacing a file keeps the reading data of the replaced name, as before.
    require(Storage.writeFile("/out/~new.epub", "book deleted"), "write a new edition");
    require(davMove("/out/~new.epub", "/out/taken.epub", false) == 412, "Overwrite: F");
    require(davMove("/out/~new.epub", "/out/taken.epub") == 204 && hasReadingData("/out/taken.epub", "deleted"),
            "Overwrite: T");

    // Other files and folders.
    require(Storage.writeFile("/in/note.bin", "x") && webMove("/in/note.bin", "/out") == 200 &&
                Storage.exists("/out/note.bin"),
            "a file that is no book");
    require(davMove("/dav", "/dav2") == 201 && Storage.exists("/dav2/renamed.epub"), "a folder over WebDAV");
    LOG_INF("SMOKE", "Simulator smoke test passed: file moves");
    std::_Exit(0);
  }
};

bool tickFileMoveSmokeTest() {
  if (!std::getenv("CROSSINK_SIMULATOR_SMOKE_FILE_MOVES")) return false;
  FileMoveSmokeTest::run();
  return true;
}
#endif
