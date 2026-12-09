#pragma once
// Diagnostics over serial, for a connection that was not there when something happened:
//   status   what the device is doing now (firmware, pack, pet, art)
//   files    the files on the internal flash, with their sizes
//   log      the lines printed through ppLog() since boot (pp_diag_log.h)
// Nothing here changes the game or a file.

#include <Arduino.h>

// Prints to the serial port and keeps the text for the "log" command. Only for lines about
// the game, the art and the screen: never for anything about an identity or its keys, which
// stay on Serial and so are never kept. Call from loop() and setup() only.
Print& ppLog();

// True when cmd was one of the commands above (and was answered).
bool ppDiagCommand(const char* cmd);
