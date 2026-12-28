# Books from OneDrive, a Telegram bot or a web portal (PLAN 61)

Design note, 2026-12-28. Nothing here is built: each way needs a decision from the owner first. Flash and RAM figures
marked "estimate" are guesses from the size of comparable code in this firmware, not measurements.

## What the reader has already

| Way | Reader and phone on the same Wi-Fi? | Account | Needs a computer or server that is on |
| --- | --- | --- | --- |
| Web page, WebDAV (File Transfer) | yes | no | no |
| Calibre Wireless | yes | no | yes |
| Nearby sending between two readers | no Wi-Fi network needed | no | no |
| OPDS catalogue | no | the catalogue's | yes (or a public catalogue) |
| Plugins (SD card) | no | the service's | no |

What is missing for people without a server: send a book from the phone while the reader is somewhere else or asleep,
and pick it up later. All three ideas are answers to that one need.

## A. Telegram bot

The user makes their own bot (@BotFather gives a token), types or pastes the token on the reader's web page, and sends
books to the bot from any phone. On the reader, "Receive from Telegram" joins Wi-Fi, asks for new messages, downloads
the files and stops. Nothing runs in the background.

- **From the owner:** nothing to register. A decision is needed, because the books and the bot belong to a third party.
- **Limits of the service** ([Bot API](https://core.telegram.org/bots/api), read 2026-12-28): a bot can download files
  up to 20 MB; messages wait at most 24 hours, so a book sent on Monday is gone by Wednesday if the reader was not opened.
- **Security.** The token is part of every address (`/bot<token>/getUpdates`): whoever sees the address owns the bot.
  - Only a client that checks certificates may be used. On X3 / X4 the reader has ~59 KB of heap free during downloads,
    too little for that client; the one that fits there (wolfSSL) checks no certificate. So: X4 Classic, X4 Pro and
    Plus only, unless the wolfSSL client learns to check certificates first.
  - `HttpDownloader` logs addresses, so it needs a way to leave this one out of the serial log and the support export.
  - Anyone can write to a bot. Pairing: the reader shows a 6-digit code, the first chat that sends it is stored, files
    from every other chat are ignored. Accepted: EPUB, TXT, MOBI, XTC, at most 20 MB, a cleaned file name, never over an
    existing book.
  - Bot chats are not end-to-end encrypted: Telegram can read the books and knows who sent them.
- **Cost (estimate):** 10-15 KB flash, no RAM while unused, one settings page, a page on the web for the token.
- **Test:** a fake Bot API on 127.0.0.1 covers all of it; the real service needs somebody's bot.

## B. OneDrive

Sign-in by code ([device code flow](https://learn.microsoft.com/en-us/entra/identity-platform/v2-oauth2-device-code)):
the reader shows a code, the user approves it on the phone, the reader keeps a refresh token and lists one folder.

- **From the owner:** an app registration with Microsoft (the client id goes into the firmware), its name, privacy text
  and publisher details, and looking after it for as long as the feature exists. If the registration lapses, it stops
  for everybody.
- **Security:** a refresh token on a card anyone can take out. Microsoft Graph has a permission for the app's own folder
  only (`Files.ReadWrite.AppFolder`); nothing wider should be asked for. The same certificate limit applies on X3 / X4.
- **Cost (estimate):** 15-25 KB flash (sign-in, token renewal, listing, paging), JSON answers of several KB in RAM.
- The reader's **plugins** already offer sign-in by code and on-reader catalogues, and live on the card: OneDrive, Google
  Drive or Dropbox as a plugin costs no flash, and whoever publishes it registers the app.

## C. A web portal of our own

A site where people sign in, upload books and link a reader.

- **From the owner:** a server and storage paid every month, a domain, accounts, deletion requests, abuse and copyright
  complaints: the site would hold other people's books. This is a service to run, not a feature.
- **Privacy:** the owner could see what everybody reads. No other part of this project works like that.
- **Cost (estimate):** ~10 KB flash; for people who want this, a self-hosted OPDS server does it with no new code.

## Recommendation

1. **C: no.** A self-hosted OPDS server covers it without making the owner a host of other people's books.
2. **B: not in the firmware.** As a plugin, if somebody wants to look after the registration.
3. **A: the only one worth its flash**, for X4 Classic, X4 Pro and Plus, off until a token is entered. Worth starting only if the owner
   wants to use it: the 24-hour wait means it suits "send now, open the reader tonight", not a shelf in the cloud.

Not started, because each point is the owner's to decide: whether a third party may carry the books at all, whether a feature
the owner's X3 cannot have is wanted, and whether the 24-hour limit is acceptable.

## Questions for the owner

- Would you use the Telegram bot yourself, on the X4 Pro or the Plus?
- Is it all right that the X3 and X4 do not get it?
- Is a OneDrive plugin wanted at all, and who would register it?
