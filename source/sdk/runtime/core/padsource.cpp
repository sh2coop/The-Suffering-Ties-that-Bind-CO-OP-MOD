// [local change, The Suffering: Ties That Bind] is a controller plugged into this PC, or made by a program for
// someone far away? (padsource.h)
//
// The owner plays split screen with a friend over Parsec. Parsec gives the friend's controller to Windows as an
// Xbox 360 controller of its own making, and SDL found it before the owner's own: it was controller 1, and the
// owner's presses in the title and the main menu did nothing (the owner's sessions 24 to 32 of 2026-11-28). Here is
// how the two differ in Windows' device tree (seen on the owner's PC, 2026-11-29):
//   own:       HID\VID_045E&PID_02FF&IG_00 <- USB\VID_045E&PID_02FF&IG_00 <- USB\VID_2E24&PID_0423 <- USB\ROOT_HUB30
//              <- PCI\... <- ACPI\PNP0A08 <- ROOT\ACPI_HAL <- HTREE\ROOT
//   ViGEm's:   HID\VID_045E&PID_028E&IG_00 <- USB\VID_045E&PID_028E&IG_00 <- USB\VID_045E&PID_028E <- ROOT\SYSTEM
//              <- HTREE\ROOT
//   Parsec's:  the same under its "Parsec Virtual USB Adapter", ROOT\USB
// A controller in someone's hands at this PC comes through one of the PC's buses (PCI, ACPI); a made one does not.
#include "core/padsource.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cfgmgr32.h>

#pragma comment(lib, "cfgmgr32.lib")

namespace input {

namespace {

std::string Upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string DeviceId(DEVINST node) {
    char id[MAX_DEVICE_ID_LEN] = "";
    if (CM_Get_Device_IDA(node, id, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS) return {};
    return Upper(id);
}

bool StartsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

}  // namespace

const char* SourceName(Source s) {
    switch (s) {
        case Source::Local: return "this PC's own";
        case Source::Remote: return "made by a program (Parsec, Steam Remote Play, ViGEm or the like)";
        default: return "cannot tell where it is";
    }
}

Source PadSource(uint16_t vendor, uint16_t product, std::string* why) {
    auto say = [&](const std::string& s) {
        if (why) *why = s;
    };
    if (!vendor && !product) {
        say("no maker or product number");
        return Source::Unknown;
    }
    // the numbers as the buses write them: USB, Bluetooth LE, Bluetooth
    char forms[4][40];
    std::snprintf(forms[0], sizeof forms[0], "VID_%04X&PID_%04X", vendor, product);
    std::snprintf(forms[1], sizeof forms[1], "VID&02%04X_PID&%04X", vendor, product);
    std::snprintf(forms[2], sizeof forms[2], "VID&0002%04X_PID&%04X", vendor, product);
    std::snprintf(forms[3], sizeof forms[3], "VID&0001%04X_PID&%04X", vendor, product);

    ULONG len = 0;
    constexpr ULONG kFlags = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    if (CM_Get_Device_ID_List_SizeA(&len, "HID", kFlags) != CR_SUCCESS || len < 2) {
        say("Windows lists no HID devices");
        return Source::Unknown;
    }
    std::vector<char> list(len);
    if (CM_Get_Device_ID_ListA("HID", list.data(), len, kFlags) != CR_SUCCESS) {
        say("Windows' list of HID devices could not be read");
        return Source::Unknown;
    }
    int local = 0, remote = 0;
    std::string seen;
    for (const char* id = list.data(); *id; id += std::strlen(id) + 1) {
        DEVINST node;
        if (CM_Locate_DevNodeA(&node, const_cast<char*>(id), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) continue;
        std::vector<std::string> chain{Upper(id)};
        for (int depth = 0; depth < 16 && CM_Get_Parent(&node, node, 0) == CR_SUCCESS; depth++) chain.push_back(DeviceId(node));
        bool match = false, bus = false;
        for (const std::string& c : chain) {
            for (const char* f : forms) match = match || c.find(f) != std::string::npos;
            bus = bus || StartsWith(c, "PCI\\") || StartsWith(c, "ACPI\\") || StartsWith(c, "ACPI_HAL\\");
        }
        if (!match) continue;
        (bus ? local : remote)++;
        // the device and the top of its chain under the tree's root
        std::string top = chain.size() >= 2 ? chain[chain.size() - 2] : chain.back();
        if (!seen.empty()) seen += "; ";
        seen += chain.front() + " under " + top;
    }
    char head[96];
    std::snprintf(head, sizeof head, "%04X:%04X, %d on the PC's buses, %d not: ", vendor, product, local, remote);
    say(head + (seen.empty() ? std::string("no such device in Windows' tree") : seen));
    if (local && !remote) return Source::Local;
    if (remote && !local) return Source::Remote;
    return Source::Unknown;  // none, or both kinds with the same numbers
}

}  // namespace input
