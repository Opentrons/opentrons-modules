#pragma once
#include <algorithm>
#include <array>
#include <concepts>
#include <cstdint>
#include <optional>
#include <variant>

#include "core/bit_utils.hpp"
#include "core/version.hpp"
#include "plate-hotel/bin_msg_ids.hpp"
#include "plate-hotel/binary_parse.hpp"
#include "plate-hotel/errors.hpp"
#include "systemwide.h"

// this is the max size of the double_buffer used in freertos_message_queue
constexpr uint16_t MAX_MESSAGE_SIZE = 512U * 2;
constexpr uint16_t MAX_EEPROM_MSG_LEN = 8;
constexpr size_t SERIAL_NUMBER_LENGTH = SYSTEM_WIDE_SERIAL_NUMBER_LENGTH;
namespace platehotel {
namespace messages {

template <platehotel::ids::BinaryMessageId MType>
struct BinaryFormatMessage {
    auto operator==(const BinaryFormatMessage& other) const -> bool = default;
    BinaryFormatMessage(uint32_t msg_ind) {
        index = msg_ind;
        length = 0;
    }
    [[nodiscard]] auto message_ind() const { return index; }

  protected:
    static const auto message_type = MType;
    // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)
    uint32_t index;
    // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)
    uint16_t length;
};

struct Echo : BinaryFormatMessage<platehotel::ids::BinaryMessageId::echo> {
    Echo(uint32_t msg_ind, uint16_t len,
         std::array<uint8_t, MAX_MESSAGE_SIZE> dat)
        : BinaryFormatMessage(msg_ind) {
        length = std::min(len, MAX_MESSAGE_SIZE);
        std::copy_n(dat.begin(), length, data.begin());
    }

    template <bit_utils::ByteIterator Input, typename Limit>
    static auto parse(Input body, Limit limit)
        -> std::variant<std::monostate, Echo> {
        uint16_t type = 0;
        uint16_t len = 0;
        uint32_t msg_ind = 0;
        std::array<uint8_t, MAX_MESSAGE_SIZE> data{};
        body = bit_utils::bytes_to_int(body, limit, type);
        body = bit_utils::bytes_to_int(body, limit, msg_ind);
        body = bit_utils::bytes_to_int(body, limit, len);
        if (body + len > limit) {
            return std::monostate{};
        }
        len = std::min(static_cast<size_t>(len), data.size());
        std::copy_n(body, len, data.begin());
        return Echo(msg_ind, len, data);
    }

    template <bit_utils::ByteIterator Output, typename Limit>
    auto serialize(Output body, Limit limit) const -> Output {
        auto iter =
            bit_utils::int_to_bytes(uint16_t(message_type), body, limit);
        iter = bit_utils::int_to_bytes(index, iter, limit);
        iter = bit_utils::int_to_bytes(length, iter, limit);
        iter = std::copy_n(data.begin(), length, iter);
        return iter;
    }

    auto operator==(const Echo& other) const -> bool = default;

  private:
    std::array<uint8_t, MAX_MESSAGE_SIZE> data{};
};

struct Ack : BinaryFormatMessage<platehotel::ids::BinaryMessageId::ack> {
    Ack(uint32_t msg_ind) : BinaryFormatMessage(msg_ind) {}

    template <bit_utils::ByteIterator Output, typename Limit>
    auto serialize(Output body, Limit limit) const -> Output {
        auto iter =
            bit_utils::int_to_bytes(uint16_t(message_type), body, limit);
        iter = bit_utils::int_to_bytes(index, iter, limit);
        iter = bit_utils::int_to_bytes(length, iter, limit);
        return iter;
    }
};

struct AckFailed
    : BinaryFormatMessage<platehotel::ids::BinaryMessageId::ack_failed> {
    AckFailed(uint32_t msg_ind) : BinaryFormatMessage(msg_ind) {}

    template <bit_utils::ByteIterator Output, typename Limit>
    auto serialize(Output body, Limit limit) const -> Output {
        auto iter =
            bit_utils::int_to_bytes(uint16_t(message_type), body, limit);
        iter = bit_utils::int_to_bytes(index, iter, limit);
        iter = bit_utils::int_to_bytes(length, iter, limit);
        return iter;
    }
};

struct DeviceInfoRequest
    : BinaryFormatMessage<
          platehotel::ids::BinaryMessageId::device_info_request> {
    DeviceInfoRequest(uint32_t msg_ind) : BinaryFormatMessage(msg_ind) {}
    template <bit_utils::ByteIterator Input, typename Limit>
    static auto parse(Input body, Limit limit)
        -> std::variant<std::monostate, DeviceInfoRequest> {
        uint16_t type = 0;
        uint32_t msg_ind = 0;
        uint16_t len = 0;
        body = bit_utils::bytes_to_int(body, limit, type);
        body = bit_utils::bytes_to_int(body, limit, msg_ind);
        body = bit_utils::bytes_to_int(body, limit, len);
        if (len > 0) {
            return std::monostate{};
        }
        return DeviceInfoRequest(msg_ind);
    }

    auto operator==(const DeviceInfoRequest& other) const -> bool = default;
};

struct DeviceInfoResponse
    : BinaryFormatMessage<
          platehotel::ids::BinaryMessageId::device_info_response> {
    DeviceInfoResponse(uint32_t msg_ind,
                       std::array<char, SERIAL_NUMBER_LENGTH> ser,
                       const char* hw_ver, const char* fw_ver)
        : BinaryFormatMessage(msg_ind) {
        serial = ser;
        hw_version = hw_ver;
        fw_version = fw_ver;
        length = std::strlen(hw_version) + std::strlen(fw_version);
    }

    template <bit_utils::ByteIterator Output, typename Limit>
    auto serialize(Output body, Limit limit) const -> Output {
        auto iter =
            bit_utils::int_to_bytes(uint16_t(message_type), body, limit);
        iter = bit_utils::int_to_bytes(index, iter, limit);
        iter = bit_utils::int_to_bytes(length, iter, limit);
        iter = std::copy_n(hw_version, std::strlen(hw_version), iter);
        iter = std::copy_n(fw_version, std::strlen(fw_version), iter);
        return iter;
    }

    auto operator==(const DeviceInfoResponse& other) const -> bool = default;

  private:
    std::array<char, SERIAL_NUMBER_LENGTH> serial{};
    const char* hw_version;
    const char* fw_version;
};

struct EnterBootloader
    : BinaryFormatMessage<
          platehotel::ids::BinaryMessageId::enter_bootloader_request> {
    EnterBootloader(uint32_t msg_ind) : BinaryFormatMessage(msg_ind) {}
    template <bit_utils::ByteIterator Input, typename Limit>
    static auto parse(Input body, Limit limit)
        -> std::variant<std::monostate, EnterBootloader> {
        uint16_t type = 0;
        uint32_t msg_ind = 0;
        uint16_t len = 0;
        body = bit_utils::bytes_to_int(body, limit, type);
        body = bit_utils::bytes_to_int(body, limit, msg_ind);
        body = bit_utils::bytes_to_int(body, limit, len);
        if (len > 0) {
            return std::monostate{};
        }
        return EnterBootloader(msg_ind);
    }

    auto operator==(const EnterBootloader& other) const -> bool = default;
};

struct ExecuteEnterBootloader
    : BinaryFormatMessage<
          platehotel::ids::BinaryMessageId::execute_enter_bootloader> {
    ExecuteEnterBootloader(uint32_t msg_ind, uint32_t resp_id)
        : BinaryFormatMessage(msg_ind) {
        response_id = resp_id;
    }
    [[nodiscard]] auto responding_to_id() const { return response_id; }
    auto operator==(const ExecuteEnterBootloader& other) const
        -> bool = default;

  private:
    uint32_t response_id;
};

struct ForceUSBDisconnect
    : BinaryFormatMessage<
          platehotel::ids::BinaryMessageId::force_usb_disconnect> {
    ForceUSBDisconnect(uint32_t msg_ind, size_t ret_addr, uint32_t resp_id)
        : BinaryFormatMessage(msg_ind) {
        return_address = ret_addr;
        response_id = resp_id;
        length = sizeof(size_t) + sizeof(uint32_t);
    }
    [[nodiscard]] auto disconnect_return_address() const {
        return return_address;
    }
    [[nodiscard]] auto responding_to_id() const { return response_id; }

  private:
    uint32_t response_id;
    size_t return_address;
};

struct WriteEEPromRequest
    : BinaryFormatMessage<
          platehotel::ids::BinaryMessageId::write_eeprom_request> {
    WriteEEPromRequest(uint32_t msg_ind, uint16_t len, uint16_t dat_addr,
                       uint16_t dat_len,
                       std::array<uint8_t, MAX_EEPROM_MSG_LEN> dat)
        : BinaryFormatMessage(msg_ind) {
        length = len;
        data_address = dat_addr;
        data_length = std::min(dat_len, MAX_EEPROM_MSG_LEN);
        std::copy_n(dat.begin(), data_length, data.begin());
    }

    template <bit_utils::ByteIterator Input, typename Limit>
    static auto parse(Input body, Limit limit)
        -> std::variant<std::monostate, WriteEEPromRequest> {
        uint16_t type = 0;
        uint32_t msg_ind = 0;
        uint16_t len = 0;
        uint16_t data_addr = 0;
        uint16_t data_len = 0;
        std::array<uint8_t, MAX_EEPROM_MSG_LEN> data{};
        body = bit_utils::bytes_to_int(body, limit, type);
        body = bit_utils::bytes_to_int(body, limit, msg_ind);
        body = bit_utils::bytes_to_int(body, limit, len);
        if (body + len > limit) {
            return std::monostate{};
        }
        body = bit_utils::bytes_to_int(body, limit, data_addr);
        body = bit_utils::bytes_to_int(body, limit, data_len);
        if (data_len > MAX_EEPROM_MSG_LEN) {
            return std::monostate{};
        }
        std::copy_n(body, data_len, data.begin());
        return WriteEEPromRequest(msg_ind, len, data_addr, data_len, data);
    }

    auto operator==(const WriteEEPromRequest& other) const -> bool = default;

  private:
    uint16_t data_address;
    uint16_t data_length;
    std::array<uint8_t, MAX_EEPROM_MSG_LEN> data{};
};

struct ReadEEPromRequest
    : BinaryFormatMessage<
          platehotel::ids::BinaryMessageId::read_eeprom_request> {
    ReadEEPromRequest(uint32_t msg_ind, uint16_t len, uint16_t dat_addr,
                      uint16_t dat_len)
        : BinaryFormatMessage(msg_ind) {
        length = len;
        data_address = dat_addr;
        data_length = dat_len;
    }

    template <bit_utils::ByteIterator Input, typename Limit>
    static auto parse(Input body, Limit limit)
        -> std::variant<std::monostate, ReadEEPromRequest> {
        uint16_t type = 0;
        uint32_t msg_ind = 0;
        uint16_t len = 0;
        uint16_t data_addr = 0;
        uint16_t data_len = 0;
        body = bit_utils::bytes_to_int(body, limit, type);
        body = bit_utils::bytes_to_int(body, limit, msg_ind);
        body = bit_utils::bytes_to_int(body, limit, len);
        if (body + len > limit or len != 2 * sizeof(uint16_t)) {
            return std::monostate{};
        }
        body = bit_utils::bytes_to_int(body, limit, data_addr);
        body = bit_utils::bytes_to_int(body, limit, data_len);
        return ReadEEPromRequest(msg_ind, len, data_addr, data_len);
    }

    auto operator==(const ReadEEPromRequest& other) const -> bool = default;

  private:
    uint16_t data_address;
    uint16_t data_length;
};

struct ReadEEPromResponse
    : BinaryFormatMessage<
          platehotel::ids::BinaryMessageId::read_eeprom_response> {
    ReadEEPromResponse(uint32_t msg_ind, uint16_t len, uint16_t dat_addr,
                       uint16_t dat_len,
                       std::array<uint8_t, MAX_EEPROM_MSG_LEN> dat)
        : BinaryFormatMessage(msg_ind) {
        data_address = dat_addr;
        data_length = std::min(dat_len, MAX_EEPROM_MSG_LEN);
        length = len;
        std::copy_n(dat.begin(), data_length, data.begin());
    }

    template <bit_utils::ByteIterator Output, typename Limit>
    auto serialize(Output body, Limit limit) const -> Output {
        auto iter =
            bit_utils::int_to_bytes(uint16_t(message_type), body, limit);
        iter = bit_utils::int_to_bytes(index, iter, limit);
        iter = bit_utils::int_to_bytes(length, iter, limit);
        iter = bit_utils::int_to_bytes(data_address, iter, limit);
        iter = bit_utils::int_to_bytes(data_length, iter, limit);
        iter = std::copy_n(data.begin(), data_length, iter);
        return iter;
    }

    auto operator==(const ReadEEPromResponse& other) const -> bool = default;

  private:
    uint16_t data_address;
    uint16_t data_length;
    std::array<uint8_t, MAX_EEPROM_MSG_LEN> data{};
};

struct GetResetReason
    : BinaryFormatMessage<platehotel::ids::BinaryMessageId::get_reset_reason> {
    GetResetReason(uint32_t msg_ind) : BinaryFormatMessage(msg_ind) {}
    template <bit_utils::ByteIterator Input, typename Limit>
    static auto parse(Input body, Limit limit)
        -> std::variant<std::monostate, GetResetReason> {
        uint16_t type = 0;
        uint32_t msg_ind = 0;
        uint16_t len = 0;
        body = bit_utils::bytes_to_int(body, limit, type);
        body = bit_utils::bytes_to_int(body, limit, msg_ind);
        body = bit_utils::bytes_to_int(body, limit, len);
        if (len > 0) {
            return std::monostate{};
        }
        return GetResetReason(msg_ind);
    }
};

struct GetResetReasonResponse
    : BinaryFormatMessage<
          platehotel::ids::BinaryMessageId::get_reset_reason_response> {
    GetResetReasonResponse(uint32_t msg_ind, uint16_t res)
        : BinaryFormatMessage(msg_ind) {
        length = sizeof(uint16_t);
        reason = res;
    }
    template <bit_utils::ByteIterator Output, typename Limit>
    auto serialize(Output body, Limit limit) const -> Output {
        auto iter =
            bit_utils::int_to_bytes(uint16_t(message_type), body, limit);
        iter = bit_utils::int_to_bytes(index, iter, limit);
        iter = bit_utils::int_to_bytes(length, iter, limit);
        iter = bit_utils::int_to_bytes(reason, iter, limit);
        return iter;
    }

    auto operator==(const GetResetReasonResponse& other) const
        -> bool = default;

  private:
    uint16_t reason;
};

struct SetSerialNumber
    : BinaryFormatMessage<platehotel::ids::BinaryMessageId::set_serial_number> {
    SetSerialNumber(uint32_t msg_ind, uint16_t len,
                    std::array<char, SERIAL_NUMBER_LENGTH> sn)
        : BinaryFormatMessage(msg_ind) {
        length = len;
        std::copy_n(sn.begin(), SERIAL_NUMBER_LENGTH, serial.begin());
    }

    [[nodiscard]] auto serial_number() const { return serial; }

    template <bit_utils::ByteIterator Input, typename Limit>
    static auto parse(Input body, Limit limit)
        -> std::variant<std::monostate, SetSerialNumber> {
        uint16_t type = 0;
        uint32_t msg_ind = 0;
        uint16_t len = 0;
        body = bit_utils::bytes_to_int(body, limit, type);
        body = bit_utils::bytes_to_int(body, limit, msg_ind);
        body = bit_utils::bytes_to_int(body, limit, len);
        if (body + len > limit or len != SERIAL_NUMBER_LENGTH) {
            return std::monostate{};
        }
        std::array<char, SERIAL_NUMBER_LENGTH> sn{};
        std::copy_n(body, SERIAL_NUMBER_LENGTH, sn.begin());
        return SetSerialNumber(msg_ind, len, sn);
    }

  private:
    std::array<char, SERIAL_NUMBER_LENGTH> serial{};
};

// HostCommTaskMessage list must be a superset of the messages in the parser
using HostCommTaskMessage =
    std::variant<std::monostate, Echo, Ack, AckFailed, EnterBootloader,
                 GetResetReason, SetSerialNumber, DeviceInfoRequest,
                 ForceUSBDisconnect, WriteEEPromRequest, ReadEEPromRequest,
                 ReadEEPromResponse, GetResetReasonResponse>;

using SystemTaskMessage =
    std::variant<std::monostate, EnterBootloader, ExecuteEnterBootloader,
                 DeviceInfoRequest, GetResetReason, SetSerialNumber>;

using UITaskMessage = std::variant<std::monostate>;

using HardwareTaskMessage = std::variant<std::monostate>;

// using Parser = binary_parse::Parser<
//   Echo, DeviceInfoRequest, EnterBootloader, WriteEEPromRequest,
//   ReadEEPromRequest>;

};  // namespace messages
};  // namespace platehotel
