/*
 * firmware-specific functions, data, and hooks for host comms control
 */
#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "FreeRTOS.h"
#include "firmware/firmware_tasks.hpp"
#include "firmware/freertos_message_queue.hpp"
#include "firmware/usb_hardware.h"
#include "hal/double_buffer.hpp"
#include "plate-hotel/binary_parse.hpp"
#include "plate-hotel/host_comms_task.hpp"
#include "plate-hotel/messages.hpp"
#include "task.h"

/** Sadly this must be manually duplicated from usbd_cdc.h */
constexpr size_t CDC_BUFFER_SIZE = 512U;

// Store any static data for USB comms
struct CommsTaskFreeRTOS {
    double_buffer::DoubleBuffer<uint8_t, CDC_BUFFER_SIZE * 4> rx_buf;
    double_buffer::DoubleBuffer<uint8_t, CDC_BUFFER_SIZE * 4> tx_buf;
    uint8_t *committed_rx_buf_ptr;
};

static auto cdc_init_handler() -> uint8_t *;
static auto cdc_deinit_handler() -> void;
// NOLINTNEXTLINE(readability-named-parameter)
static auto cdc_rx_handler(uint8_t *, uint32_t *) -> uint8_t *;

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
static auto plate_hotel_parser = binary_parse::Parser{};

namespace host_comms_control_task {

enum class Notifications : uint8_t {
    INCOMING_MESSAGE = 1,
};


// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
static tasks::FirmwareTasks::HostCommsQueue
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
    _comms_queue(static_cast<uint8_t>(Notifications::INCOMING_MESSAGE),
                 "Comms Queue");

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
static CommsTaskFreeRTOS _local_task = {
    .rx_buf = {}, .tx_buf = {}, .committed_rx_buf_ptr = nullptr};

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
static auto _top_task = host_comms_task::HostCommsTask(_comms_queue, nullptr);

auto run(tasks::FirmwareTasks::QueueAggregator *aggregator) -> void {
    auto *local_task = &_local_task;
    auto *top_task = &_top_task;

    auto *handle = xTaskGetCurrentTaskHandle();

    _comms_queue.provide_handle(handle);
    top_task->provide_aggregator(aggregator);
    aggregator->register_queue(_comms_queue);

    usb_hw_init(&cdc_rx_handler, &cdc_init_handler, &cdc_deinit_handler);
    usb_hw_start();
    local_task->committed_rx_buf_ptr = local_task->rx_buf.committed()->data();
    _comms_queue.set_ready();
    while (true) {
        uint8_t *tx_end =
            top_task->run_once(local_task->tx_buf.accessible()->begin(),
                               local_task->tx_buf.accessible()->end());
        if (!top_task->may_connect()) {
            usb_hw_stop();
        } else if (tx_end != local_task->tx_buf.accessible()->data()) {
            local_task->tx_buf.swap();
            usb_hw_send(
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
                reinterpret_cast<uint8_t *>(
                    local_task->tx_buf.committed()->data()),
                tx_end - local_task->tx_buf.committed()->data());
            vTaskDelay(1);
        }
    }
}

}  // namespace host_comms_control_task

static auto cdc_init_handler() -> uint8_t * {
    using namespace host_comms_control_task;
    _local_task.committed_rx_buf_ptr = _local_task.rx_buf.committed()->data();
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    return reinterpret_cast<uint8_t *>(_local_task.committed_rx_buf_ptr);
}

static auto cdc_deinit_handler() -> void {
    using namespace host_comms_control_task;
    _local_task.committed_rx_buf_ptr = _local_task.rx_buf.committed()->data();
}

// these casting helper functions make it possible to send an element from one
// variant to a variant type that is a super set of that variant. If it is not a
// super set this will not compile
template <class... Args>
struct variant_cast_proxy {
    std::variant<Args...> v;

    // extracted into helper function
    template <class... ToArgs>
    static constexpr auto is_convertible() noexcept -> bool {
        return (std::is_convertible_v<Args, std::variant<ToArgs...>> && ...);
    }

    template <class... ToArgs,
              std::enable_if_t<is_convertible<ToArgs...>(), int> = 0>
    operator std::variant<ToArgs...>() const {
        return std::visit(
            [](auto &&arg) -> std::variant<ToArgs...> {
                if constexpr (std::is_convertible_v<decltype(arg),
                                                    std::variant<ToArgs...>>) {
                    return arg;
                }
            },
            v);
    }
};

template <class... Args>
auto variant_cast(const std::variant<Args...> &v)
    -> variant_cast_proxy<Args...> {
    return {v};
}

/*
** CDC_Receive is a callback hook invoked from the CDC class internals in an
**
** interrupt context. Buf points to the pre-provided rx buf, into which the data
** from the hardware-isolated USB packet memory area has been copied; Len is a
** pointer to the length of data.
**
** - We always start after a buffer swap with the beginning of the committed
**   buffer
** - When we receive a message we swap the buffers
**     and  send the one that just got swapped out to the task for parsing
*/

// NOLINTNEXTLINE(readability-non-const-parameter)
static auto cdc_rx_handler(uint8_t *Buf, uint32_t *Len) -> uint8_t * {
    using namespace host_comms_control_task;
    uint16_t type = 0;
    std::ignore = bit_utils::bytes_to_int(
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        Buf, Buf + sizeof(platehotel::ids::BinaryMessageId), type);
    auto message = plate_hotel_parser.parse(
        platehotel::ids::BinaryMessageId(type),
        _local_task.rx_buf.committed()->data(),
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        Buf + *Len);
    // if parse didn't return anything it means it was malformed so send an
    // ack_failed
    if (std::get_if<std::monostate>(&message) != nullptr) {
        static_cast<void>(_top_task.get_message_queue().try_send_from_isr(
            platehotel::messages::AckFailed(0)));
    } else {
        static_cast<void>(_top_task.get_message_queue().try_send_from_isr(
            variant_cast(message)));
    }
    _local_task.rx_buf.swap();
    _local_task.committed_rx_buf_ptr = _local_task.rx_buf.committed()->data();
    return _local_task.committed_rx_buf_ptr;
}
