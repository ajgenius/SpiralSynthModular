# libSpumoni

Layered packages: a container (ZIP, tar, or a directory), a manifest, one
folder per save point, and a content-addressed store of assets shared by
every save point (Package Ver 2). Journals, JSON deltas and checkpoints
are not included. The external JSON library that Package used for
manifests was removed; `Spumoni::JSON` in this directory is the JSON
reader of the whole tree (libspiralcore and the host read the file
contract, plugin manifests and the JSON form of a description through it).


This library is an AI-generated draft. It was written to work out packages
and the file pieces around them, not as a stable interface. Expect the
structure to be reworked before anything here is ABI stable.

It is built as `libSpumoni.a` and linked into `libspiralcore`, which
depends on it and never the reverse.

`Package::FormatVersion` is 2. A newer stamp is refused. An optional
application metadata file is still written when `Layout::MetadataName`
is set; that file is not a journal.

## Files and platforms

`File` is an open file, on disk or in memory. `System` is every call made to
the operating system: `PosixSystem.cpp` for Unix, `WinSystem.cpp` for Windows.
A new platform is one more of those, picked in `configure.ac` and `Makefile.am`,
and nothing else changes. Paths are UTF-8 with `/` between the names everywhere.

## JSON

`Spumoni::JSON` is a C++03 DOM:

- `ParseJSONText(text, &error)`, `ParseJSON(fileName, &error)`: strict
  (duplicate keys, invalid UTF-8, a NUL byte, more than 64 nested
  containers or 16 MiB are refused)
- `MakeNull`, `MakeBoolean`, `MakeNumber` (lexeme kept as text), `MakeString`,
  `MakeArray`, `MakeObject`
- `Get(key)`, `At(index)`, `Keys()` (sorted), `Size`, `GetType`, `Text`,
  `AsBool`, `Integer(long&)`
- `SetOwned` / `AppendOwned` (take ownership)
- `Duplicate`
- `Stringify(pretty)` with object keys sorted
- `JSONOwner` holds a value in `std::auto_ptr`

`Package::Application::Describe` / `Accept` take `Spumoni::JSON`.
