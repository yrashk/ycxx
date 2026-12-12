// Retain the language server's JSON interface over the shared implementation.
export module ycxx.lsp:json;

import ycxx.json;

export namespace ycxx::lsp {
using json::Array;
using json::Json;
using json::Object;
using json::dump;
using json::from_json;
using json::parse;
using json::to_json;
}
