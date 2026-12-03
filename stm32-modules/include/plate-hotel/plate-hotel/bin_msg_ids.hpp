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
    force_usb_disconnect = 0x6,
    enter_bootloader_response = 0x7,
    write_eeprom_request = 0x8,
    read_eeprom_request = 0x9,
    read_eeprom_response = 0xA,
    get_reset_reason = 0xB,
    get_reset_reason_response = 0xC,
    set_serial_number = 0xD,
};

}  // namespace platehotel::ids
