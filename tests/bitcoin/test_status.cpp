// The streamed Bitcoin status object, including optional HTTP/age fields.
#include "StatusJson.h"
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include <string>

struct StringSink : smalltv::Sink {
  std::string text;
  bool write(const char* data, size_t count) override { text.append(data, count); return true; }
};

int main() {
  StringSink sink;
  smalltv::PieceWriter<7> out(sink);  // force many small writes
  smalltv::writeStatusBitcoin(out, "THB", 7, [](size_t i) {
    smalltv::StatusBitcoinFeed f;
    static const char* const names[] = {"height", "fees", "price", "difficulty", "hashrate", "quote index", "quote"};
    f.name = names[i];
    f.stage = i == 2 ? "HTTP error" : (i == 4 ? "low heap" : "ok");
    f.error = i >= 2;
    if (i < 3) f.http = i == 2 ? 429 : 200;
    if (i != 3) { f.hasTried = true; f.triedAgo = 12 + i; }
    if (i < 2) { f.hasOk = true; f.okAgo = 20 + i; }
    return f;
  });
  out.flush();
  std::string json = std::string("{\"before\":0") + sink.text + "}";
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, json);
  if (err) { std::printf("bad status JSON: %s\n%s\n", err.c_str(), json.c_str()); return 1; }
  JsonObject b = doc["bitcoin"];
  const char* currency = b["currency"];
  JsonArrayConst feeds = b["feeds"].as<JsonArrayConst>();
  if (!b || !currency || strcmp(currency, "THB") || feeds.size() != 7) return 2;
  JsonObjectConst f0 = feeds[0];
  JsonObjectConst f2 = feeds[2];
  JsonObjectConst f3 = feeds[3];
  JsonObjectConst f4 = feeds[4];
  if (f0["http"].as<int>() != 200 || f0["okAgo"].as<int>() != 20) return 3;
  if (!f2["error"].as<bool>() || f2["http"].as<int>() != 429) return 4;
  if (!f3["triedAgo"].isNull() || !f3["okAgo"].isNull()) return 5;
  const char* stage = f4["stage"];
  if (!stage || strcmp(stage, "low heap")) return 6;
  std::printf("bitcoin status JSON tests passed\n");
  return 0;
}
