#pragma once

#include <Arduino.h>

// Initialises the IR emitter and receiver pins, and loads any
// previously saved commands from flash (Preferences).
void irInit();

enum class IrLearnResult { Saved, NoSignal, StorageError };

// Names are used as NVS keys (15 characters at most) and stored in a
// comma-separated index, so only letters, digits, '_' and '-' are valid.
bool irIsValidName(const String &name);

// Puts the receiver into listen mode for up to IR_LEARN_TIMEOUT ms and
// saves the captured raw signal under `name` in flash.
// `name` must satisfy irIsValidName().
IrLearnResult irLearn(const String &name);

// Replays the raw signal stored under `name`.
// Returns false if the name is not found in flash.
bool irSend(const String &name);

// Returns a JSON array string of all saved command names.
// Example: ["ac_on","ac_off"]
String irListCommands();

// Removes the command stored under `name` from flash.
// Returns false if the name did not exist.
bool irDelete(const String &name);
