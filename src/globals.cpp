#include "commands.hpp"
#include "state.hpp"
#include "basic_commands.hpp"

volatile size_t mcc::interrupt_count = 0;
std::mutex mcc::interrupt_mutex{};

void mcc::pre_command_checks() {

}
void mcc::post_command_checks() {
    mcc::state::state_safe([]() {
        if (!mcc::state::active_config) return;

        mcc::state::active_config->reload_config_from_file();
    });
}

si::Version siv = si::Version(VERSION_MAJOR,VERSION_MINOR,VERSION_PATCH);
si::UpdateProtocol pr{"https://si.inthestars.xyz",443,APP_NAME,siv};
