/**
 * @file system_task.hpp
 * @brief Primary interface for the system task
 *
 */
#pragma once

#include "core/ack_cache.hpp"
#include "core/queue_aggregator.hpp"
#include "core/version.hpp"
#include "hal/message_queue.hpp"
#include "plate-hotel/messages.hpp"
#include "plate-hotel/tasks.hpp"

namespace system_task {

template <typename Policy>
concept SystemExecutionPolicy = requires(Policy& p) {
    {p.enter_bootloader()};
    {
        p.set_serial_number(std::array<char, SYSTEM_WIDE_SERIAL_NUMBER_LENGTH>{
            "TESTSNXxxxxxxxxxxxxxxxx"})
        } -> std::same_as<errors::ErrorCode>;
    {
        p.get_serial_number()
        } -> std::same_as<std::array<char, SYSTEM_WIDE_SERIAL_NUMBER_LENGTH>>;
};

using Message = platehotel::messages::SystemTaskMessage;

template <template <class> class QueueImpl>
requires MessageQueue<QueueImpl<Message>, Message>
class SystemTask {
  private:
    using Queue = QueueImpl<Message>;
    using Aggregator = typename tasks::Tasks<QueueImpl>::QueueAggregator;
    using Queues = typename tasks::Tasks<QueueImpl>;

    static constexpr size_t MY_ADDRESS = Queues::SystemAddress;

    // Mark ID's for bootloader prep activities
    using BootloaderPrepCache = AckCache<4, int>;

  public:
    explicit SystemTask(Queue& q, Aggregator* aggregator = nullptr)
        : message_queue(q),
          task_registry(aggregator),
          // NOLINTNEXTLINE(readability-redundant-member-init)
          _prep_cache() {}
    SystemTask(const SystemTask& other) = delete;
    auto operator=(const SystemTask& other) -> SystemTask& = delete;
    SystemTask(SystemTask&& other) noexcept = delete;
    auto operator=(SystemTask&& other) noexcept -> SystemTask& = delete;
    ~SystemTask() = default;

    auto provide_aggregator(Aggregator* aggregator) {
        task_registry = aggregator;
    }

    template <SystemExecutionPolicy Policy>
    auto run_once(Policy& policy) -> void {
        auto message = Message(std::monostate());
        message_queue.recv(&message);

        if (!_initialized) {
            policy.initialize();
            _initialized = true;
        }

        auto visit_helper = [this, &policy](auto& message) -> void {
            this->visit_message(message, policy);
        };
        std::visit(visit_helper, message);
    }

  private:
    template <SystemExecutionPolicy Policy>
    auto visit_message(const std::monostate& message, Policy& policy) -> void {
        static_cast<void>(message);
        static_cast<void>(policy);
    }

    template <SystemExecutionPolicy Policy>
    auto visit_message(const platehotel::messages::DeviceInfoRequest& message,
                       Policy& policy) {
        auto response = platehotel::messages::DeviceInfoResponse(
            message.message_ind(), policy.get_serial_number(),
            version::fw_version(), version::hw_version());
        static_cast<void>(
            task_registry->send_to_address(response, Queues::HostCommsAddress));
    }

    template <SystemExecutionPolicy Policy>
    auto visit_message(const platehotel::messages::GetResetReason& msg,
                       Policy& policy) -> void {
        auto reason = policy.last_reset_reason();

        auto response = platehotel::messages::GetResetReasonResponse(
            msg.message_ind(), reason);
        static_cast<void>(
            task_registry->send_to_address(response, Queues::HostCommsAddress));
    }

    template <SystemExecutionPolicy Policy>
    auto visit_message(const platehotel::messages::SetSerialNumber& message,
                       Policy& policy) {
        auto response = platehotel::messages::Ack(message.message_ind());
        policy.set_serial_number(message.serial_number());
        static_cast<void>(
            task_registry->send_to_address(response, Queues::HostCommsAddress));
    }

    template <SystemExecutionPolicy Policy>
    auto visit_message(const platehotel::messages::EnterBootloader& message,
                       Policy& policy) {
        // Must disconnect USB before restarting
        auto id = _prep_cache.add(0);
        auto usb_msg = platehotel::messages::ForceUSBDisconnect(
            message.message_ind(), MY_ADDRESS, id);
        if (!task_registry->send_to_address(usb_msg,
                                            Queues::HostCommsAddress)) {
            _prep_cache.remove_if_present(id);
        }

        if (_prep_cache.empty()) {
            policy.enter_bootloader();
        }
    }

    template <SystemExecutionPolicy Policy>
    auto visit_message(
        const platehotel::messages::ExecuteEnterBootloader& message,
        Policy& policy) {
        auto res = _prep_cache.remove_if_present(message.message_ind());
        if (std::holds_alternative<std::monostate>(res)) {
            // We have no record of this id - ignore it
            return;
        }
        if (_prep_cache.empty()) {
            // All prep activities done, enter bootloader now
            policy.enter_bootloader();
        }
    }

    Queue& message_queue;
    Aggregator* task_registry;
    BootloaderPrepCache _prep_cache;
    bool _initialized{false};
};

}  // namespace system_task
