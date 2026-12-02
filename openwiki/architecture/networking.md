---
type: "Reference"
title: "HTTPS client"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-aa39079db031f068b91246a2
    resource: repo://source/http.c
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-b02050c17d1c8cce42412a11
    resource: repo://source/settings.c
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# HTTPS client

`source/http.c` is a deliberately small HTTPS GET client, described in its own header comment as
using "the console's SSL service (the same trust store as system clients)" and writing "one file
at a time". There is no libcurl, no HTTP/1.1 keep-alive, no POST, and no cookie jar.

## One-shot lifecycle

```
http_global_init()  →  socketInitializeDefault() + sslInitialize(1)   (idempotent, once)
http_download*()    →  serialised by a mutex, one request per call
http_global_exit()  →  sslExit() + socketExit()
```

`http_global_init()` is idempotent: each resource has its own ready flag, and a failure leaves
the earlier stage initialised. `main.c` calls it once at startup and treats failure as
"Network is unavailable", which disables installs but still lets the app show cached
catalogues.

A static `Mutex` guards `http_download_cancel()` because two pieces of state are global and
shared: the 128 KiB `g_reader_buffer` and the SSL/network singletons. This means brewstore can
only ever perform one download at a time; the installer's worker thread is the only caller, and
batch mode is sequential for the same reason.

## URL parsing

`url_parse()` accepts only `https://` — there is no plaintext HTTP path in the codebase, which
matches the `https`-only validation in the catalogue, manifest, repositories and settings
layers. It extracts host (no bracketed IPv6 form), optional `:port` (default 443), and the path
(default `/`). `url_parse()` rejects a host or path that does not fit the fixed 256/1024-byte
buffers.

`connect_tcp()` resolves with `getaddrinfo()` and tries each returned address, applying 512 KiB
socket send/receive buffers. On total failure the error message includes the last IP attempted
and `strerror(errno)`, which is the only useful diagnostic a user can report.

## TLS verification

Verification is explicit and mandatory:

```c
sslConnectionSetVerifyOption(&tls->connection,
                             SslVerifyOption_PeerCa |
                             SslVerifyOption_HostName |
                             SslVerifyOption_DateCheck);
```

Peer CA chain, host name match and certificate date are all on; there is no override flag, no
"ignore certificate" setting, and no skip-verify branch. The context is created with
`SslVersion_Auto24` so the console's trust store and negotiated version are used rather than an
old TLS fixed by the app. The socket descriptor is handed to the SSL layer with
`SslOptionType_DoNotCloseSocket`, and socket-level `SO_RCVTIMEO`/`SO_SNDTIMEO` are 20 s so a
stalled peer cannot hang the install forever.

## Request and response

Requests are `GET` with `Host`, `User-Agent: brewstore/0.1`, `Accept: */*` and
`Connection: close`; the `Host` header carries `:port` only when the port is not 443. Response
headers are read byte-by-byte until `\r\n\r\n` and capped at 16 KiB (`HTTP_MAX_HEADER`), then
parsed for `Content-Length`, `Transfer-Encoding: chunked` and `Location`.

Status handling:

- `3xx` — `Location` is resolved relative to the request URL (`//host/…`, `/abs`, `rel`), and the
  request is restarted. Depth is capped at `HTTP_MAX_REDIRECTS` (4); a redirect without a
  usable location fails. The redirect target is re-validated by `url_parse()`, so a redirect
  cannot downgrade to plaintext.
- `200` — the body is streamed.
- anything else — `"HTTP status %d"` and failure. There is no retry, no partial-content resume
  and no range request.

Body framing is handled in three modes by `copy_body()`: chunked (parse hex length + CRLF
terminator, per chunk), `Content-Length` (exact bytes), and close-delimited (read to EOF). A
truncated chunk, truncated length-delimited body, or an invalid chunk size is an error, not a
short file: brewstore never installs a body it could not fully read.

## Limits and cancellation

- `HTTP_MAX_BODY` is 1 GiB; `write_body()` fails once the accumulated body would exceed it.
- Progress and cancellation are polled at every buffer boundary through
  `HttpProgressCallback` / `HttpCancelCallback`. A cancel returns `-2` (distinct from `-1`
  failure) so the installer can tell "user aborted" from "download broke" and suppress the
  spurious `B` press.
- `main.c` additionally sets `job->size_exceeded` at 64 KiB over the expected size.

## Integrity while streaming

`download_once()` creates a `Sha256Context` before the body is read and calls
`sha256ContextUpdate()` inside `write_body()` for every buffer written to disk. When the transfer
completes, `sha256ContextGetHash()` is hex-encoded into the caller's 65-byte buffer. The digest
therefore describes exactly the bytes on disk, and no second pass over a possibly 1 GiB file is
needed.

## Atomic write

The body is written to `<dest>.tmp`, flushed and closed, then `rename()`d over `dest`. If the
rename fails the destination is removed and the rename retried once, then the temporary file is
removed and the call fails. On any error path the temporary file is deleted, so `cache/` never
accumulates partial downloads; a leftover `.tmp` should be treated as a bug.

## Download proxy

`http_set_proxy_prefix()` stores an opaque prefix that `download_once()` prepends to any
`https://` URL that does not already start with it, so a proxy is expressed as URL rewriting
(`https://proxy.example/https://real.host/path`). Settings validates it as an `https://` URL
with no spaces, quotes, backslashes or newlines. Because the prefix is applied before
`url_parse()`, the proxy host becomes the TLS peer and the real host appears in the path; that is
the documented behaviour of `downloadProxy`, not a transparent tunnel.

## Error surface

`http_result_text()` returns only `"ok"` or `"failed"`; the real message is composed into the
caller's `err` buffer with the `set_error()` helper. Callers in `main.c` surface that text
directly in the status line and in `cache/catalog.log`.

## Related reading

- [Repositories and asset resolution](sources.md) for what brewstore downloads and why.
- [Coding conventions](../conventions.md) for the `set_error` / fixed-buffer patterns used here.
