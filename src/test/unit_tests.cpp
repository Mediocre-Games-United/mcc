#include "unit_tests.hpp"
#include "ansi.hpp"
#include "commands.hpp"
#include "compiler.hpp"
#include "config_file.hpp"
#include "file.hpp"
#include "libs.hpp"
#include "logger.hpp"
#include "packager.hpp"
#include "shell.hpp"
#include "version.hpp"
#include "workers.hpp"
#include <format>
#include <functional>
#include "time.hpp"
#include "os.hpp"

static mcc::compiler::BuildType buildtype = &mcc::compiler::build_type_release;
#ifdef _WIN32
static mcc::compiler::Platform platform = &mcc::compiler::platform_windows;
#else
static mcc::compiler::Platform platform = &mcc::compiler::platform_linux;
#endif
static mcc::config::ExportType exptype = NULL;

static U8 link_test(mcc::config::ConfigObject *cfg,mcc::version::Version ver,fpath testpath) {
    fpath build_path = mcc::compiler::get_build_path(cfg,buildtype,platform,exptype,ver);

    string nm = platform->get_exe_name("run_test");
    string lobjs = "";

    fpath exe_path = testpath / nm;
    for (auto &c : cfg->sub_projects) {
        fpath sub_build_path = mcc::compiler::get_build_path(c,buildtype,platform,exptype,ver);
        lobjs = std::format("{} -L{}/out -l{}",lobjs,(sub_build_path),c->get_raw_name());
    }

    if (cfg->model == mcc::config::ConfigModel::SINGLE_EXECUTABLE) {
        string objs = std::format("{}/main.o {}/test.o ",(testpath),(testpath));
        for (auto &o : cfg->source_files) {
            fpath ofile = mcc::compiler::get_obj_path(o.path,".o");

            objs += std::format("{} ",(ofile));
        }

        U8 c = mcc::compiler::link_object(build_path,exe_path,objs,lobjs,cfg,platform);
        if (c) return c;
    } else {
        string objs = std::format("{}/main.o {}/test.o",(testpath),(testpath));
        lobjs = std::format("{} -L{}/out -l{}",lobjs,(build_path),cfg->get_raw_name());


        U8 c = mcc::compiler::link_object(build_path,exe_path,objs,lobjs,cfg,platform);
        if (c) return c;
    }


    U8 code = mcc::libs::copy_libs(build_path / testpath,exe_path,cfg,buildtype,platform,exptype,ver);
    if (code) return code;

    code = mcc::packager::package(build_path / testpath,cfg,buildtype,platform,exptype,ver);
    if (code) return code;

    return 0;
}
static std::mutex progress_mutex{};
static size_t progress_index = 0;
static size_t progress_max = 0;

static void log_test_progress() {
    progress_mutex.lock();
    progress_index += 1;
    cbu::log_info(std::format("Progress: {}/{} ({:.2f}%)",progress_index,progress_max,F64(progress_index) / F64(progress_max) * 100.0));
    progress_mutex.unlock();
}
static U8 build_test(mcc::config::ConfigObject *cfg,mcc::version::Version ver) {
    for (auto &c : cfg->sub_projects) {
        U8 code = build_test(c,ver);
        if (code) return code;
    }

    cbu::log_verbose(std::format("Test main: {}",(cfg->test_main_source.path)));
    vector<std::function<void()>> work{};

    fpath build_path = mcc::compiler::get_build_path(cfg,buildtype,platform,exptype,ver);
    fpath srcdir = cfg->directory / cfg->src_directory;

    std::atomic<bool> succesful = true;
    bool did_compile = false;
    for (auto t : cfg->test_files) {
        string flags = std::format("-DIS_IN_TEST=1 -DCURRENT_TEST_NAME=\"\\\"{}\\\"\"",t.name);

        fpath opath = fpath("tests") / t.name;
        work.push_back([opath,t,build_path,srcdir,&succesful,&did_compile,&ver,cfg,flags]() {

            U8 code = mcc::compiler::build_object(srcdir,build_path,{
                .src_path = t.path,
                .obj_path = opath / "test.o",
                .dep_path = opath / "test.d"
            },&did_compile,ver,flags);
            if (code or mcc::consume_interrupt()) {
                succesful = false;
                return;
            }

            code = mcc::compiler::build_object(srcdir,build_path,{
                .src_path = cfg->test_main_source.path,
                .obj_path = opath / "main.o",
                .dep_path = opath / "main.d"
            },&did_compile,ver,flags);
            if (code or mcc::consume_interrupt()) {
                succesful = false;
                return;
            }

            code = link_test(cfg,ver,opath);
            if (code or mcc::consume_interrupt()) {
                succesful = false;
                return;
            }
        });
    }

    if (work.empty()) {
        cbu::log_warn("Program has no tests!");

        return 0;
    }
    cbu::run_tasks_sync(work);

    if (!succesful) {
        cbu::log_error(false,"Failed to build tests");
        return 1;
    }

    return 0;
}

static U8 run_test(mcc::config::ConfigObject *cfg,mcc::version::Version ver) {
    for (auto &c : cfg->sub_projects) {
        U8 code = run_test(c,ver);
        if (code) return code;
    }


    vector<std::function<void()>> test_work{};

    fpath build_path = mcc::compiler::get_build_path(cfg,buildtype,platform,exptype,ver);

    std::atomic<bool> succesful = true;
    progress_max = 0;
    progress_index = 0;
    for (auto t : cfg->test_files) {
        fpath opath = fpath("tests") / t.name;

        test_work.push_back([build_path,opath,&succesful,t]() {
            string output;

            Timer tm{main_clock};
            U8 res = cbu::run_shell_capture(build_path,std::format("{}/{}",(opath),platform->get_exe_name("run_test")),&output);
            F64 time = tm.previous_delta();
            if (mcc::consume_interrupt()) {
                succesful = false;
                return;
            }

            if (res) {
                cbu::log_error(false,std::format("Test '{}' failed in {} with output {}",cbu::ansi_wrap_bold(t.name),os_format_time(time),output));
                succesful = false;
                return;
            }

            cbu::log_success(std::format("Test '{}' succesful in {}",cbu::ansi_wrap_bold(t.name),os_format_time(time)));
            log_test_progress();
        });
        progress_max += 1;
    }

    succesful = true;
    cbu::run_tasks_sync(test_work);

    if (!succesful) {
        cbu::log_error(false,"Tests failed!");
        return 1;
    }
    cbu::log_success("All tests succesful!");

    return 0;
}

U8 mcc::test::run_all_tests(mcc::config::ConfigObject *cfg) {
    U8 c;
    cbu::log_info("Building program...");
    c = mcc::compiler::build_all(cfg,buildtype,platform,cfg->version,exptype);
    if (c) return c;

    cbu::log_info("Creating package...");
    c = mcc::packager::package_all(cfg,buildtype,platform,exptype,cfg->version);
    if (c) return c;

    cbu::log_info("Building tests");
    if (build_test(cfg,cfg->version)) return -1;
    cbu::log_success("Tests built succesfully, starting tests...");
    return run_test(cfg,cfg->version);
}
