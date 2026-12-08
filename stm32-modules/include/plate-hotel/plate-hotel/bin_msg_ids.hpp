#pragma once

#include <cstdint>

namespace platehotel::ids {

/** USB Binary message ID. */
enum class BinaryMessageId : uint16_t {
    echo = 0x0,
    ack = 0x1,
    ack_failed = 0x2,
    device_info_request = 0x3,
    device_info_response = 0x4,
    enter_bootloader_request = 0x5,
    get_reset_reason = 0x6,
    get_reset_reason_response = 0x7,
    set_serial_number = 0x8,

    // EEPROM start with 100
    write_eeprom_request = 0x100,
    read_eeprom_request = 0x101,
    read_eeprom_response = 0x102,

    // Internal only messages 900
    force_usb_disconnect = 0x900,
    execute_enter_bootloader = 0x901,

};

}  // namespace platehotel::ids
