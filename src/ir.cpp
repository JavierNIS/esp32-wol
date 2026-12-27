#include "ir.h"
#include "config.h"

#include <Preferences.h>
#include <nvs.h>
#include <IRrecv.h>
#include <IRsend.h>
#include <IRutils.h>

#define LOG_IR(fmt, ...) Serial.printf("[%8lu] [IR  ] " fmt "\n", millis(), ##__VA_ARGS__)

// Preferences namespace used for all stored IR commands.
// Each key is the command name; value is the raw uint16_t array
// serialised as raw bytes.
static constexpr const char *NVS_NS = "ir_cmds";

// Reserved key holding the comma-separated list of command names.
static constexpr const char *INDEX_KEY = "__index__";

// IRremoteESP8266 objects — constructed once in irInit().
static IRrecv *receiver = nullptr;
static IRsend *emitter  = nullptr;


void irInit() {
  // Emitter: IRsend needs the GPIO and will configure it as output.
  emitter = new IRsend(IR_EMIT_PIN);
  emitter->begin();

  // Receiver: buffer of 1024 raw edges, timeout 15 ms between bursts.
  receiver = new IRrecv(IR_RECV_PIN, 1024, 15, true);

  LOG_IR("IR emitter on GPIO %d, receiver on GPIO %d", IR_EMIT_PIN, IR_RECV_PIN);
  LOG_IR("Saved commands in flash:");

  Preferences prefs;
  prefs.begin(NVS_NS, true);   // read-only
                               // List every stored key so the boot log shows what is available.
                               // Preferences has no iterator, so we keep a separate index key.
  String index = prefs.getString(INDEX_KEY, "");
  prefs.end();

  if (index.isEmpty()) {
    LOG_IR("  (none)");
  } else {
    // Index is a comma-separated list of names.
    int start = 0;
    while (start < (int)index.length()) {
      int comma = index.indexOf(',', start);
      if (comma == -1) comma = index.length();
      LOG_IR("  %s", index.substring(start, comma).c_str());
      start = comma + 1;
    }
  }
}


// Internal: add a name to the comma-separated index stored in flash.
// Returns false if the index could not be written.
static bool indexAdd(Preferences &prefs, const String &name) {
  String index = prefs.getString(INDEX_KEY, "");
  // Avoid duplicates.
  if (index == name || index.startsWith(name + ",") ||
      index.endsWith("," + name) || index.indexOf("," + name + ",") != -1) {
    return true;
  }
  if (!index.isEmpty()) index += ',';
  index += name;
  return prefs.putString(INDEX_KEY, index) == index.length();
}

// Internal: remove a name from the index.
static void indexRemove(Preferences &prefs, const String &name) {
  String index = prefs.getString(INDEX_KEY, "");
  // Build the index back without the target name.
  String rebuilt;
  int start = 0;
  while (start < (int)index.length()) {
    int comma = index.indexOf(',', start);
    if (comma == -1) comma = index.length();
    String entry = index.substring(start, comma);
    if (entry != name) {
      if (!rebuilt.isEmpty()) rebuilt += ',';
      rebuilt += entry;
    }
    start = comma + 1;
  }
  prefs.putString(INDEX_KEY, rebuilt);
}


bool irIsValidName(const String &name) {
  if (name.isEmpty() || name.length() >= NVS_KEY_NAME_MAX_SIZE || name == INDEX_KEY) {
    return false;
  }
  for (char c : name) {
    if (!isalnum((unsigned char)c) && c != '_' && c != '-') return false;
  }
  return true;
}


IrLearnResult irLearn(const String &name) {
  if (!receiver) return IrLearnResult::NoSignal;

  LOG_IR("Learning '%s' — point the remote and press the button...", name.c_str());
  receiver->enableIRIn();

  decode_results results;
  unsigned long deadline = millis() + IR_LEARN_TIMEOUT;

  while (millis() < deadline) {
    if (receiver->decode(&results)) {
      receiver->disableIRIn();

      uint16_t *raw   = resultToRawArray(&results);
      uint16_t  count = getCorrectedRawLength(&results);

      if (count == 0 || raw == nullptr) {
        LOG_IR("Capture produced an empty signal — aborting.");
        delete[] raw;
        return IrLearnResult::NoSignal;
      }

      LOG_IR("Captured %u raw edges (protocol %s).",
          count, typeToString(results.decode_type).c_str());

      // Serialise as raw bytes and persist in NVS.
      // Layout: first 2 bytes = count (little-endian),
      //         then count * 2 bytes of uint16_t values.
      size_t  blobSize = 2 + count * sizeof(uint16_t);
      uint8_t *blob    = new uint8_t[blobSize];
      blob[0] = (uint8_t)(count & 0xFF);
      blob[1] = (uint8_t)((count >> 8) & 0xFF);
      memcpy(blob + 2, raw, count * sizeof(uint16_t));
      delete[] raw;

      Preferences prefs;
      prefs.begin(NVS_NS, false);   // read-write
      bool saved = prefs.putBytes(name.c_str(), blob, blobSize) == blobSize
                   && indexAdd(prefs, name);
      prefs.end();
      delete[] blob;

      if (!saved) {
        LOG_IR("Could not write '%s' to flash.", name.c_str());
        return IrLearnResult::StorageError;
      }

      LOG_IR("'%s' saved to flash.", name.c_str());
      return IrLearnResult::Saved;
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }

  receiver->disableIRIn();
  LOG_IR("Timeout waiting for IR signal — '%s' not saved.", name.c_str());
  return IrLearnResult::NoSignal;
}


bool irSend(const String &name) {
  if (!emitter) return false;

  Preferences prefs;
  prefs.begin(NVS_NS, true);
  size_t blobSize = prefs.getBytesLength(name.c_str());

  if (blobSize < 2) {
    prefs.end();
    LOG_IR("Command '%s' not found in flash.", name.c_str());
    return false;
  }

  uint8_t *blob = new uint8_t[blobSize];
  prefs.getBytes(name.c_str(), blob, blobSize);
  prefs.end();

  uint16_t count = (uint16_t)blob[0] | ((uint16_t)blob[1] << 8);
  uint16_t *raw  = new uint16_t[count];
  memcpy(raw, blob + 2, count * sizeof(uint16_t));
  delete[] blob;

  LOG_IR("Sending '%s' (%u raw edges)...", name.c_str(), count);

  // 38 kHz carrier, standard for nearly all AC remotes.
  emitter->sendRaw(raw, count, 38);
  delete[] raw;

  LOG_IR("'%s' sent.", name.c_str());
  return true;
}


String irListCommands() {
  Preferences prefs;
  prefs.begin(NVS_NS, true);
  String index = prefs.getString(INDEX_KEY, "");
  prefs.end();

  String json = "[";
  int start = 0;
  bool first = true;
  while (start < (int)index.length()) {
    int comma = index.indexOf(',', start);
    if (comma == -1) comma = index.length();
    String entry = index.substring(start, comma);
    if (!entry.isEmpty()) {
      if (!first) json += ',';
      json += '"' + entry + '"';
      first = false;
    }
    start = comma + 1;
  }
  json += "]";
  return json;
}


bool irDelete(const String &name) {
  Preferences prefs;
  prefs.begin(NVS_NS, false);

  if (prefs.getBytesLength(name.c_str()) == 0) {
    prefs.end();
    return false;
  }

  prefs.remove(name.c_str());
  indexRemove(prefs, name);
  prefs.end();

  LOG_IR("Command '%s' deleted.", name.c_str());
  return true;
}
