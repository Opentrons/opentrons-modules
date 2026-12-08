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
    enter_bootloader_response = 0x6,
    force_usb_disconnect = 0x7,
    get_reset_reason = 0x8,
    get_reset_reason_response = 0x9,
    set_serial_number = 0xA,

    // EEPROM start with 100
    write_eeprom_request = 0x100,
    read_eeprom_request = 0x101,
    read_eeprom_response = 0x102,

};

}  // namespace platehotel::ids
