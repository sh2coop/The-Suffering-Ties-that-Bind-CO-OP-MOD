#pragma once
// [local change, The Suffering: Ties That Bind] where a controller is: plugged into this PC, or made by a program
// for someone who is not at this PC (Parsec, Steam Remote Play, a ViGEm pad, ...)
#include <cstdint>
#include <string>

namespace input {

enum class Source { Unknown, Local, Remote };

// From Windows' device tree. A controller of this PC hangs off the PC's own buses (PCI, ACPI: USB ports, the
// Bluetooth radio); a made one hangs off a bus a program put in (ROOT\USB for Parsec, ROOT\SYSTEM for ViGEm). The
// controller is found by its maker and product numbers. *why says what was found, for the log.
Source PadSource(uint16_t vendor, uint16_t product, std::string* why);
const char* SourceName(Source s);

}  // namespace input
