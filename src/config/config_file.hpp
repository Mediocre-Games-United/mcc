#pragma once
#include "base_types.hpp"
#include "install_obj.hpp"
#include "logger.hpp"
#include "base_string.hpp"
#include "file.hpp"
#include "version.hpp"
#include <cstdint>
#include <format>
#include <queue>
#include <vector>
#include <optional>

#define FNAME "project.mcc"

namespace mcc::compiler {
    struct BaseTypeStruct {
        BaseTypeStruct(U8 index) : index(index) {}
        U8 index;
    };
    struct BuildTypeStruct : BaseTypeStruct {
        BuildTypeStruct(U8 index,const char *name,const char *cxx_flags,const bool compile_debug);
        const char *name;
        const char *cxx_flags;
        const bool compile_debug;
    };
    struct PlatformStruct : BaseTypeStruct{
        PlatformStruct(U8 index,const char *name,const char *toolchain);
        const char *name;
        const char *toolchain;

        virtual string get_shared_name(string libname) const = 0;
        virtual string get_exe_name(string exename) const = 0;
    };
    using BuildType = const BuildTypeStruct*;
    using Platform = const PlatformStruct*;

    BuildType get_build_type_index(U8 index);
    Platform get_platform_index(U8 index);
}
namespace mcc::config {
    struct SourceCompileTarget {
        fpath src_path;
        fpath obj_path;
        fpath dep_path;
    };
    struct SharedCompileTarget {
        string shared_object_name;
        vector<SourceCompileTarget> objects;
    };
    struct ExecutableCompileTarget {
        string executable_name;
        vector<SourceCompileTarget> objects;
        vector<SharedCompileTarget> shared;
    };
    struct SourceFileObject { // used as a guide to generate SourceCompileTarget objects
        fpath path;
        string name = "";
        bool enabled = true;

        operator bool() {
            return !name.empty();
        }
    };

    struct ExternalPackage { // package from a package manager distribution
        string name = ""; // if empty, is blank
        string link_name; // name linked with -l[name]

        inline operator bool() const {
            return !name.empty();
        }
    };
    struct ExternalBinary { // package to be downloaded with curl
        string download_url; // url to download from, if empty is blank

        string tld = "./"; // when extracting the package, skip through possible padding
        string include_path = "";

        string install_cmd = ""; // if non empty, is executed in the tld
        string bin_name; // name for the .dll.a / .so file so lib[name].dll.a/lib[name].so and added with -l[name] in linking
        string dll_name; // name for the .dll runtime file

        inline operator bool() const {
            return !download_url.empty();
        }
    };
    struct ExternalObject {
        string name;

        ExternalPackage linux_package{}; // package name from package manager
        ExternalBinary linux_ext_binary{}; // used if no package exists

        ExternalBinary win_ext_binary{}; // used for windows, if empty is skipped (such as a windows built-in)
    };


    enum class ConfigModel : U8 {
        SINGLE_EXECUTABLE           = 0, // compiles all files to a single executable file and ignores all subprojects. useful for simple or small projects without many dependencies
        SINGLE_SHARED               = 1, // compiles all files to a single shared object.
        EXECUTABLES_WITH_SHARED     = 2, // compiles subprojects into shared objects and links to them in the executables generated from mains
        APP_MOD                     = 3,
        HEADER_ONLY                 = 4, // does not compile anything
    };

    struct ExportTypeStruct : compiler::BaseTypeStruct {
        ExportTypeStruct(U8 index,const char *name);
        const char *name;
    };
    using ExportType = const ExportTypeStruct*;
    extern const ExportTypeStruct export_type_default;
    extern const ExportTypeStruct export_type_itchio;
    extern const ExportTypeStruct export_type_github;
    extern const ExportTypeStruct export_type_portable;
    extern const ExportTypeStruct export_type_shared_headers;
    extern const ExportTypeStruct export_type_bundle;
    extern const ExportTypeStruct export_type_installer;
    ExportType get_export_type_index(U8 index);

    struct ExportClass {
        ExportType type;
        compiler::Platform platform;
        compiler::BuildType buildtype;

        bool operator!=(const ExportClass &other) const {
            return type != other.type or platform != other.platform or buildtype != other.buildtype;
        }
    };

    struct SiProviderStruct : compiler::BaseTypeStruct {
        SiProviderStruct(U8 index,const char *name,si::ProviderType type);
        const char *name;
        si::ProviderType type;
    };
    using SiProvider = const SiProviderStruct*;
    struct SiTypeStruct : compiler::BaseTypeStruct {
        SiTypeStruct(U8 index,const char *name,si::InstallType type);
        const char *name;
        si::InstallType type;
    };
    using SiType = const SiTypeStruct*;

    extern const SiProviderStruct si_provider_github;
    extern const SiTypeStruct si_type_shell_script;
    SiProvider get_si_provider_index(U8 index);
    SiType get_si_type_index(U8 index);

    struct ConfigObject { // a template object that can be used to generate compile targets, should not have any functionality, only an object describing the project
        ~ConfigObject() { remove_name(); }
        bool is_temp = false;

        ConfigObject &operator=(const ConfigObject &other) = delete;

        void reload_config_from_file();
        inline void hotswap(ConfigObject &other) {
            cbu::log_debug(std::format("Hotswapping config {}",(void*) this));

            other.remove_name();
            remove_name();

            set_name(other.get_raw_name());
            register_name();

            is_temp = other.is_temp;
            directory = other.directory;
            src_directory = other.src_directory;
            has_parent_directory = other.has_parent_directory;
            parent_directory = other.parent_directory;
            autodetect_source = other.autodetect_source;
            model = other.model;

            export_types = other.export_types;
            source_files = other.source_files;
            external_objects = other.external_objects;
            main_source = other.main_source;

            version = other.version;
            itchio_username = other.itchio_username;
            itchio_project = other.itchio_project;

            si_server_url = other.si_server_url;
            si_type = other.si_type;
            si_provider = other.si_provider;

            stamp = other.stamp;
            modified = true;
        }

        string get_name();

        fpath directory;
        fpath src_directory;
        bool has_parent_directory = false;
        fpath parent_directory = "";
        bool autodetect_source = true;
        ConfigModel model;
        vector<ExportClass> export_types{};
        vector<ConfigObject*> sub_projects{};
        vector<SourceFileObject> source_files{}; // should not include main_source
        vector<SourceFileObject> header_files{}; // header files (.h, .hpp)
        vector<SourceFileObject> test_files{}; // should not include main_source or source_files
        vector<ExternalObject> external_objects{}; // libraries that are linked and included when compiling
        SourceFileObject main_source; // used as main for mode 2, otherwise ignored. optionally compiled multiple times
        SourceFileObject test_main_source; // test main

        mcc::version::Version version = {0,1,0};

        string itchio_username;
        string itchio_project;

        string install_pkg_name;
        string install_pkg_readable;

        string si_server_url = "";
        string si_username = "";
        string si_target = "";
        SiType si_type = NULL;
        SiProvider si_provider = NULL;
        inline bool has_si() const {
            return !si_server_url.empty() and si_type and si_provider;
        }

        bool is_registered = false;
        inline void set_name(string n) { name = n; }
        inline string get_raw_name() const { return name; }
        void register_name();
        void remove_name();
        inline void set_modified() {
            modified = true;
            stamp += 1;
        }
        bool modified = false;
        U32 stamp = 0;
    private:
        string name;
        size_t id = 0;
    };
    struct ExternalWrapper {
        ExternalObject obj;
        ConfigObject *cfg;
    };

    void init();
    void background();
    bool valid();

    U8 reload();
    U8 cmd();

    bool link_config(ConfigObject *obj);
    bool link_config_by_file(fpath path);
    bool set_file_current(fpath path);
    bool set_name_current(string name);

    void update_config(ConfigObject *obj);
    ConfigObject *find_config_by_name(string name);
    ConfigObject *find_config_by_path(fpath path,bool link_if_not_found = true);


    struct ConfigContainerDataBlock {
        string fpath;
        ConfigObject *obj = NULL;
    };
    struct ConfigContainer {
        ~ConfigContainer() { for (auto &s : loaded_configs) delete s; }
        vector<ConfigObject*> loaded_configs;
        fpath previous_config = "";
        queue<ConfigContainerDataBlock*> pending_datablocks;
    };
    extern ConfigContainer *current_config;
}
