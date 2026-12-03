/*
 * Interface for the firmware-specifc parts of the host comms task
 */
#pragma once

#include <cstring>
#include <tuple>

#include "core/ack_cache.hpp"
#include "core/version.hpp"
#include "errors.hpp"
#include "hal/message_queue.hpp"
#include "messages.hpp"
#include "plate-hotel/errors.hpp"
#include "plate-hotel/messages.hpp"

namespace tasks {
template <template <class> class QueueImpl>
struct Tasks;
};

static constexpr size_t TICKS_TO_WAIT_ON_SEND = 10;
namespace host_comms_task {

using Message = platehotel::messages::HostCommTaskMessage;

// By using a template template parameter here, we allow the code instantiating
// this template to do so as HostCommsTask<SomeQueueImpl> rather than
// HeaterTask<SomeQueueImpl<Message>>
template <template <class> class QueueImpl>
requires MessageQueue<QueueImpl<Message>, Message>
class HostCommsTask {
  public:
    using Queue = QueueImpl<Message>;
    using Aggregator = typename tasks::Tasks<QueueImpl>::QueueAggregator;
    using Queues = typename tasks::Tasks<QueueImpl>;

    explicit HostCommsTask(Queue& q, Aggregator* aggregator)
        : message_queue(q), task_registry(aggregator) {}
    HostCommsTask(const HostCommsTask& other) = delete;
    auto operator=(const HostCommsTask& other) -> HostCommsTask& = delete;
    HostCommsTask(HostCommsTask&& other) noexcept = delete;
    auto operator=(HostCommsTask&& other) noexcept -> HostCommsTask& = delete;
    ~HostCommsTask() = default;
    auto get_message_queue() -> Queue& { return message_queue; }
    auto provide_aggregator(Aggregator* aggregator) {
        task_registry = aggregator;
    }
    /**
     * run_once() runs one spin of the task. This means it
     * - waits for a message to come in on its queue (either from another task,
     *or from the USB input handling machinery)
     * - handles the message
     *   - which may include sending other messages
     *   - which may include writing back a response string
     *
     * A buffer for the response string is provided by the caller, and it's
     *sadly provided as a c-style pointer+length pair because that's
     *fundamentally what it is. We could wrap it as an iterator pair, but it's
     *nice to be honest.
     *
     * This function returns the amount of data it actually wrote into tx_into.
     **/

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto run_once(InputIt tx_into, InputLimit tx_limit) -> InputLimit {
        auto message = Message(std::monostate());

        // This is the call down to the provided queue. It may block
        // indefinitely
        message_queue.recv(&message);

        // We should now be guaranteed to have a message, and can visit it to do
        // our actual work.

        // we need a this-capturing lambda to pass on the call to our set of
        // member function overloads because otherwise we would need a pointer
        // to member function, and you can't really do that with variant visit.
        // we also need to current the transmit buffer details in.
        auto visit_helper = [this, tx_into,
                             tx_limit](auto& message) -> InputIt {
            return this->visit_message(message, tx_into, tx_limit);
        };

        // now, calling visit on the visit helper will pass through the calls to
        // our message handlers, and will pass through whatever the messages
        // return (aka how much data they wrote, if any) to the caller.
        return std::visit(visit_helper, message);
    }

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto handle_message(platehotel::messages::HostCommTaskMessage& m,
                        InputIt tx_into, InputLimit tx_limit) -> InputIt {
        // we need a this-capturing lambda to pass on the call to our set of
        // member function overloads because otherwise we would need a pointer
        // to member function, and you can't really do that with variant visit.
        // we also need to current the transmit buffer details in.
        auto visit_helper = [this, tx_into, tx_limit](auto& m) -> InputIt {
            return this->visit_message(m, tx_into, tx_limit);
        };

        // now, calling visit on the visit helper will pass through the calls to
        // our message handlers, and will pass through whatever the messages
        // return (aka how much data they wrote, if any) to the caller.
        return std::visit(visit_helper, m);
    }

    [[nodiscard]] auto may_connect() const -> bool { return may_connect_latch; }

  private:
    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(std::monostate& msg, InputIt tx_into,
                       InputLimit tx_limit) -> InputIt {
        std::ignore = msg;
        std::ignore = tx_into;
        std::ignore = tx_limit;
        return tx_into;
    }

    // for this very basic first pass we just want to echo back any messages we
    // receive from the host
    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::Echo& msg, InputIt tx_into,
                       InputLimit tx_limit) -> InputIt {
        return msg.serialize(tx_into, tx_limit);
    }

    // transmit the ack
    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::Ack& msg, InputIt tx_into,
                       InputLimit tx_limit) -> InputIt {
        return msg.serialize(tx_into, tx_limit);
    }

    // transmit the ack_failed
    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::AckFailed& msg, InputIt tx_into,
                       InputLimit tx_limit) -> InputIt {
        return msg.serialize(tx_into, tx_limit);
    }

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(const platehotel::messages::ForceUSBDisconnect& response,
                       InputIt tx_into, InputLimit tx_limit) -> InputIt {
        std::ignore = tx_limit;
        auto execute = platehotel::messages::ExecuteEnterBootloader(
            response.message_ind(), response.responding_to_id());
        may_connect_latch = false;
        static_cast<void>(task_registry->send_to_address(
            execute, response.disconnect_return_address(),
            TICKS_TO_WAIT_ON_SEND));
        return tx_into;
    }

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::WriteEEPromRequest& msg,
                       InputIt tx_into, InputLimit tx_limit) -> InputIt {
        std::ignore = msg;
        std::ignore = tx_into;
        std::ignore = tx_limit;
        // TODO Add eeprom support
        /*auto write_req = eeprom::message::WriteEepromMessage{
            .message_index = msg.message_ind,
            .memory_address = msg.data_address,
            .length = msg.data_length};
        std::copy_n(msg.data.begin(), msg.data_length, write_req.data.begin());
        if (!task_registry->send(write_req, TICKS_TO_WAIT_ON_SEND)) {
            auto nack = platehotel::messages::AckFailed{};
            return visit_message(nack, tx_into, tx_limit);
        } */
        return tx_into;
    }

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::ReadEEPromRequest& msg,
                       InputIt tx_into, InputLimit tx_limit) -> InputIt {
        std::ignore = msg;
        std::ignore = tx_into;
        std::ignore = tx_limit;
        // TODO Add eeprom support
        /*auto read_req = eeprom::message::ReadEepromMessage{
            .message_index = msg.message_ind,
            .memory_address = msg.data_address,
            .length = msg.data_length};
        if (!task_registry->send(read_req, TICKS_TO_WAIT_ON_SEND)) {
            auto nack = platehotel::messages::AckFailed{};
            return visit_message(nack, tx_into, tx_limit);
        }
        */
        return tx_into;
    }

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::ReadEEPromResponse& msg,
                       InputIt tx_into, InputLimit tx_limit) -> InputIt {
        return msg.serialize(tx_into, tx_limit);
    }

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::GetResetReasonResponse& msg,
                       InputIt tx_into, InputLimit tx_limit) -> InputIt {
        return msg.serialize(tx_into, tx_limit);
    }

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::EnterBootloader& msg,
                       InputIt tx_into, InputLimit tx_limit) -> InputIt {
        std::ignore = tx_limit;
        static_cast<void>(
            task_registry->send_to_address(msg, Queues::SystemAddress));
        return tx_into;
    }

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::GetResetReason& msg,
                       InputIt tx_into, InputLimit tx_limit) -> InputIt {
        std::ignore = tx_limit;
        static_cast<void>(
            task_registry->send_to_address(msg, Queues::SystemAddress));
        return tx_into;
    }

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::SetSerialNumber& msg,
                       InputIt tx_into, InputLimit tx_limit) -> InputIt {
        std::ignore = tx_limit;
        static_cast<void>(
            task_registry->send_to_address(msg, Queues::SystemAddress));
        return tx_into;
    }

    template <typename InputIt, typename InputLimit>
    requires std::forward_iterator<InputIt> &&
        std::sized_sentinel_for<InputLimit, InputIt>
    auto visit_message(platehotel::messages::DeviceInfoRequest& msg,
                       InputIt tx_into, InputLimit tx_limit) -> InputIt {
        std::ignore = tx_limit;
        static_cast<void>(
            task_registry->send_to_address(msg, Queues::SystemAddress));
        return tx_into;
    }

    Queue& message_queue;
    Aggregator* task_registry;
    bool may_connect_latch = true;
};

}  // namespace host_comms_task
