#include "cbu_state.hpp"
#include "compiler.hpp"
#include "file.hpp"
#include "install_obj.hpp"
#define CBU_RUN_SHELL_COMMAND_IMPLEMENTATION
#include "shell.hpp"

#include "background.hpp"
#include "base_types.hpp"
#include "cli.hpp"
#include "command_parser.hpp"
#include "commands.hpp"
#include "config_file.hpp"
#include "handlers.hpp"
#include "init.hpp"
#include "logger.hpp"
#include "basic_commands.hpp"
#include "state.hpp"
#include "workers.hpp"
#include <filesystem>
#include <format>
#include "protocol.hpp"



static bool is_running = true;
int standard_mode(string cmd) {
    cbu::log_verbose(std::format("CMD: '{}'",cmd));

    return mcc::run_command(cmd);
}
si::Version siv = si::Version(VERSION_MAJOR,VERSION_MINOR,VERSION_PATCH);
si::UpdateProtocol pr{"https://si.inthestars.xyz",443,APP_NAME,siv};
static void check_updates() {
    if (!pr.fetch_sync()) {
        cbu::log_warn("Failed to fetch update data");
        return;
    }

    if (!pr.is_version_outdated()) {
        cbu::log_success("Version is up-to-date!");
        return;
    }

    cbu::log_warn("Version is out of date! Run 'update' to update to the latest version");
    cbu::log_info(std::format("Current version: {}, Remote version: {}",siv.get_version_string("."),pr.get_remote_version().get_version_string(".")));
}
static void enter_interactive() {
    cbu::log_success("Entering interactive mode");

    check_updates();
    cbu::cli_init();

    string cmd;
    while (is_running) {
        cbu::cli_input("Enter command (help for help)");
        cmd = cbu::cli_get_string();

        U8 code = mcc::run_command(cmd);
        if (code == 137) {
            cbu::log_debug("Quit signal received");
            is_running = false;
        }
        if (mcc::consume_interrupt()) is_running = false;
    }
    cbu::log_info("Gracefully closing program");
    cbu::cli_deinit();
}
static int handle_parser_output(cbu::parser_output pout) {
    if (pout.values.contains('n')) {
        bool r = mcc::config::set_name_current(pout.values['n']);
        if (!r) {
            cbu::log_error(false,"Name not found!");
            return -1;
        }
    } else if (pout.values.contains('c')) {
        bool r = mcc::config::set_file_current(pout.values['c']);
        if (!r) {
            cbu::log_error(false,"File not found!");
            return -1;
        }
    } else if (pout.flags.contains('t')) {
        auto temp = new mcc::config::ConfigObject();
        temp->is_temp = true;

        temp->directory = std::filesystem::current_path();
        temp->src_directory = "src";
        temp->model = mcc::config::ConfigModel::SINGLE_EXECUTABLE;
        temp->set_name("temp");
        temp->export_types.push_back({
            .type = &mcc::config::export_type_default,
#ifdef _WIN32
            .platform = &mcc::compiler::platform_windows,
#else
            .platform = &mcc::compiler::platform_linux,
#endif
            .buildtype = &mcc::compiler::build_type_editor,
        });

        mcc::config::update_config(temp);
        mcc::state::state_safe([temp]() {
            mcc::state::active_config = temp;
            mcc::state::current_project = temp->directory;
        });
    } else if (pout.flags.contains('h')) {
        bool r = mcc::config::set_file_current(std::filesystem::current_path() / FNAME);
        if (!r) {
            cbu::log_error(false,"File not found!");
            return -1;
        }
    } else {
        if (std::filesystem::exists(pout.cmd)) {
            if (!mcc::config::set_file_current(pout.cmd)) {
                cbu::log_error(false,"Could not activate file!");
                return -1;
            }
            pout.cmd = "";
        }
    }

    if (pout.cmd.empty()) {
        enter_interactive();
        return 0;
    } else {
        return standard_mode(pout.cmd);
    }

    return 0;
}

int main(int argc,char *argv[]) {
    cbu::init_log_saving();

    int exit = 0;
    cbu::set_interrupt_handler(mcc::interrupt_count);

    cbu::log_debug(std::format("argc: {}",argc));
    for (int i = 0; i < argc; i ++) {
        cbu::log_debug(std::format("argv[{}]: '{}'",i,argv[i]));
    }

    cbu::log_info("Starting program");

    cbu::parser_output pout = cbu::parse_args(argc,argv,{
        cbu::parser_flag('t',"temp","Generates a temporary config in the current working directory for monolithic executables that require no linking steps"),
        cbu::parser_flag('h',"here","If a config exists at CWD, set it as current for the operation"),
    },{
        cbu::parser_val(cbu::parser_flag('n',"config-name","Same as --config but set the config by name rather than filepath")),
        cbu::parser_val(cbu::parser_flag('c',"config","Sets the current config filepath, if not present the current working directory will be used instead")),
    });
    cbu::log_verbose(std::format("Parser returned {}",pout));


    fpath e = cbu::get_exe_path();
    cbu::log_debug(std::format("Exe path: {}",e));
    if (pout.can_proceed and pout.valid) {
        cbu::init();
        mcc::basic_commands::init();
        mcc::start_background();

        exit = handle_parser_output(pout);

        mcc::end_background();
        cbu::deinit();
    } else if (!pout.valid) {
        cbu::log_error(false,pout.err);
    }

    cbu::log_debug("Closed succesfully");
    cbu::finish_log_saving();
    return exit;
}
