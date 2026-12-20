#include "binary.hpp"
#include "config_file.hpp"
#include "base_string.hpp"
#include "logger.hpp"
#include <format>
#include "config_file_format.hpp"
#include "time.hpp"
#include "os.hpp"


cbu::BinaryFileSection *ConfigFileFormatV2::get_sections() {
    return new cbu::MainBinaryFileSection({
        new cbu::U32BinarySection([](void *obj,auto value) { // stamp
            auto *c = (cf*) obj;
            c->stamp = value;
        },[](void *obj) -> U32 {
            cf *c = (cf*) obj;
            return c->stamp;
        }),
        new cbu::U32BinarySection([](void *obj,auto value) { // version major
            auto *c = (cf*) obj;
            c->version.major = value;
        },[](void *obj) -> U32 {
            cf *c = (cf*) obj;
            return c->version.major;
        }),
        new cbu::U32BinarySection([](void *obj,auto value) { // version minor
            auto *c = (cf*) obj;
            c->version.minor = value;
        },[](void *obj) -> U32 {
            cf *c = (cf*) obj;
            return c->version.minor;
        }),
        new cbu::U32BinarySection([](void *obj,auto value) { // version patch
            auto *c = (cf*) obj;
            c->version.patch = value;
        },[](void *obj) -> U32 {
            cf *c = (cf*) obj;
            return c->version.patch;
        }),
        new cbu::U8BinarySection([](void *obj,auto value) { // model
            cf *c = (cf*) obj;
            mcc::config::ConfigModel model;
            switch (value) {
                case 0: {
                    model = mcc::config::ConfigModel::SINGLE_EXECUTABLE;
                    break;
                }
                case 1: {
                    model = mcc::config::ConfigModel::SINGLE_SHARED;
                    break;
                }
                case 2: {
                    model = mcc::config::ConfigModel::EXECUTABLES_WITH_SHARED;
                    break;
                }
                case 4: {
                    model = mcc::config::ConfigModel::HEADER_ONLY;
                    break;
                }
                default: {
                    cbu::log_error(false,std::format("Invalid config model {}",value));
                    model = mcc::config::ConfigModel::SINGLE_EXECUTABLE;
                }
            }

            c->model = model;
        },[](void *obj) -> U8 {
            return (U8) ((cf*) obj)->model;
        }),
        new cbu::PadUntilBinaryFileSection(1000),
        new cbu::StringBinarySection([](void *obj,auto value) { // name
            cf *c = (cf*) obj;
            c->set_name(value);
        },[](void *obj) -> string {
            return ((cf*) obj)->get_raw_name();
        }),
        new cbu::StringBinarySection([](void *obj,auto value) { // srcdir
            cf *c = (cf*) obj;
            c->src_directory = value;
        },[](void *obj) -> string {
            return ((cf*) obj)->src_directory;
        }),
        new cbu::RepeatingBinarySection([](void *u,size_t *size,size_t *len) -> void* { // external objects
            auto *obj = (cf*) u;
            *len = obj->external_objects.size();
            *size = sizeof(mcc::config::ExternalObject);

            if (*len == 0) return NULL;
            return obj->external_objects.data();
        },[](void*) {},{
            new cbu::DataBinarySection([](void *obj, void *data) {
                auto *co = (mcc::config::ExternalObject*) data;
                auto *c = (cf*) obj;

                if (co->name.empty()) return;

                c->external_objects.push_back(mcc::config::ExternalObject(*co));
            },[]() -> void* { return new mcc::config::ExternalObject(); },[](void *obj) { delete (mcc::config::ExternalObject*) obj; },{
                new cbu::StringBinarySection([](void *obj,auto value) { // name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->name;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux package name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_package.name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_package.name;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux package link name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_package.link_name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_package.link_name;
                }),

                new cbu::StringBinarySection([](void *obj,auto value) { // linux bin download url
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_ext_binary.download_url = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_ext_binary.download_url;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux bin tld
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_ext_binary.tld = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_ext_binary.tld;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux bin include
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_ext_binary.include_path = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_ext_binary.include_path;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux bin install cmd
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_ext_binary.install_cmd = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_ext_binary.install_cmd;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux bin name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_ext_binary.bin_name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_ext_binary.bin_name;
                }),

                new cbu::StringBinarySection([](void *obj,auto value) { // win bin download url
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.download_url = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.download_url;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // win bin tld
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.tld = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.tld;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // win bin include
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.include_path = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.include_path;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // win bin install cmd
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.install_cmd = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.install_cmd;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // win bin name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.bin_name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.bin_name;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // win dll name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.dll_name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.dll_name;
                }),
            })
        },false),
        new cbu::StringBinarySection([](void *obj,auto value) { // parent directory
            cf *c = (cf*) obj;
            string str = value;
            c->has_parent_directory = !str.empty();
            if (!str.empty()) {
                c->parent_directory = str;
            }

        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            if (!c->has_parent_directory) return "";

            return c->parent_directory;
        }),
        new cbu::RepeatingBinarySection([](void *u,size_t *size,size_t *len) -> void* { // export types
            auto *obj = (cf*) u;
            *len = obj->export_types.size();
            *size = sizeof(mcc::config::ExportClass);

            if (*len == 0) return NULL;
            return obj->export_types.data();
        },[](void*) {},{
            new cbu::DataBinarySection([](void *u,void *d) {
                auto *obj = (cf*) u;
                auto *exp = (mcc::config::ExportClass*) d;

                obj->export_types.push_back(*exp);
            },[]() -> void* { return new mcc::config::ExportClass(); },[](void *u) { delete (mcc::config::ExportClass*) u; },{
                new cbu::U8BinarySection([](void *u,auto value) {
                    auto *obj = (mcc::config::ExportClass*) u;
                    obj->type = mcc::config::get_export_type_index(value);;
                },[](void *u) -> U8 {
                    auto *obj = (mcc::config::ExportClass*) u;
                    return U8(obj->type->index);
                }),
                new cbu::U8BinarySection([](void *u,auto value) {
                    auto *obj = (mcc::config::ExportClass*) u;
                    obj->platform = mcc::compiler::get_platform_index(value);
                },[](void *u) -> U8 {
                    auto *obj = (mcc::config::ExportClass*) u;
                    return U8(obj->platform->index);
                }),
                new cbu::U8BinarySection([](void *u,auto value) {
                    auto *obj = (mcc::config::ExportClass*) u;
                    obj->buildtype = mcc::compiler::get_build_type_index(value);
                },[](void *u) -> U8 {
                    auto *obj = (mcc::config::ExportClass*) u;
                    return U8(obj->buildtype->index);
                })
            })
        },false),
        new cbu::StringBinarySection([](void *obj,auto value) { // itchio username
            cf *c = (cf*) obj;
            c->itchio_username = value;
        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            return c->itchio_username;
        }),
        new cbu::StringBinarySection([](void *obj,auto value) { // itchio project
            cf *c = (cf*) obj;
            c->itchio_project = value;
        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            return c->itchio_project;
        }),
        new cbu::StringBinarySection([](void *obj,auto value) { // installer id
            cf *c = (cf*) obj;
            c->install_pkg_name = value;
        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            return c->install_pkg_name;
        }),
        new cbu::StringBinarySection([](void *obj,auto value) { // installer readable
            cf *c = (cf*) obj;
            c->install_pkg_readable = value;
        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            return c->install_pkg_readable;
        }),
        new cbu::StringBinarySection([](void *obj,auto value) { // si server
            cf *c = (cf*) obj;
            c->si_server_url = value;
        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            return c->si_server_url;
        }),
        new cbu::RepeatingBinarySection([](void *u,size_t *size,size_t *len) -> void* { // si types
            auto *obj = (cf*) u;
            *len = obj->si_types.size();
            *size = sizeof(mcc::config::SiClass);

            if (*len == 0) return NULL;
            return obj->si_types.data();
        },[](void*) {},{
            new cbu::DataBinarySection([](void *u,void *d) {
                auto *obj = (cf*) u;
                auto *si = (mcc::config::SiClass*) d;

                obj->si_types.push_back(*si);
            },[]() -> void* { return new mcc::config::SiClass(); },[](void *u) { delete (mcc::config::SiClass*) u; },{
                new cbu::U8BinarySection([](void *u,auto value) {
                    auto *obj = (mcc::config::SiClass*) u;
                    obj->type = mcc::config::get_si_type_index(value);
                },[](void *u) -> U8 {
                    auto *obj = (mcc::config::SiClass*) u;
                    return U8(obj->type->index);
                }),
                new cbu::U8BinarySection([](void *u,auto value) {
                    auto *obj = (mcc::config::SiClass*) u;
                    obj->provider = mcc::config::get_si_provider_index(value);
                },[](void *u) -> U8 {
                    auto *obj = (mcc::config::SiClass*) u;
                    return U8(obj->provider->index);
                }),
            })
        },false),
    });
}

cbu::BinaryFileSection *ConfigFileFormatV1::get_sections() {
    return new cbu::MainBinaryFileSection({
        new cbu::StringBinarySection([](void *obj,auto value) { // name
            cf *c = (cf*) obj;
            c->set_name(value);
        },[](void *obj) -> string {
            return ((cf*) obj)->get_raw_name();
        }),
        new cbu::StringBinarySection([](void *obj,auto value) { // srcdir
            cf *c = (cf*) obj;
            c->src_directory = value;
        },[](void *obj) -> string {
            return ((cf*) obj)->src_directory;
        }),
        new cbu::U8BinarySection([](void *obj,auto value) { // model
            cf *c = (cf*) obj;
            mcc::config::ConfigModel model;
            switch (value) {
                case 0: {
                    model = mcc::config::ConfigModel::SINGLE_EXECUTABLE;
                    break;
                }
                case 1: {
                    model = mcc::config::ConfigModel::SINGLE_SHARED;
                    break;
                }
                case 2: {
                    model = mcc::config::ConfigModel::EXECUTABLES_WITH_SHARED;
                    break;
                }
                case 4: {
                    model = mcc::config::ConfigModel::HEADER_ONLY;
                    break;
                }
                default: {
                    cbu::log_error(false,std::format("Invalid config model {}",value));
                    model = mcc::config::ConfigModel::SINGLE_EXECUTABLE;
                }
            }

            c->model = model;
        },[](void *obj) -> U8 {
            return (U8) ((cf*) obj)->model;
        }),
        new cbu::RepeatingBinarySection([](void *u,size_t *size,size_t *len) -> void* { // external objects
            auto *obj = (cf*) u;
            *len = obj->external_objects.size();
            *size = sizeof(mcc::config::ExternalObject);

            if (*len == 0) return NULL;
            return obj->external_objects.data();
        },[](void*) {},{
            new cbu::DataBinarySection([](void *obj, void *data) {
                auto *co = (mcc::config::ExternalObject*) data;
                auto *c = (cf*) obj;

                if (co->name.empty()) return;

                c->external_objects.push_back(mcc::config::ExternalObject(*co));
            },[]() -> void* { return new mcc::config::ExternalObject(); },[](void *obj) { delete (mcc::config::ExternalObject*) obj; },{
                new cbu::StringBinarySection([](void *obj,auto value) { // name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->name;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux package name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_package.name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_package.name;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux package link name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_package.link_name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_package.link_name;
                }),

                new cbu::StringBinarySection([](void *obj,auto value) { // linux bin download url
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_ext_binary.download_url = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_ext_binary.download_url;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux bin tld
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_ext_binary.tld = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_ext_binary.tld;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux bin include
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_ext_binary.include_path = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_ext_binary.include_path;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux bin install cmd
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_ext_binary.install_cmd = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_ext_binary.install_cmd;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // linux bin name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->linux_ext_binary.bin_name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->linux_ext_binary.bin_name;
                }),

                new cbu::StringBinarySection([](void *obj,auto value) { // win bin download url
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.download_url = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.download_url;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // win bin tld
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.tld = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.tld;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // win bin include
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.include_path = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.include_path;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // win bin install cmd
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.install_cmd = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.install_cmd;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // win bin name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.bin_name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.bin_name;
                }),
                new cbu::StringBinarySection([](void *obj,auto value) { // win dll name
                    auto *c = (mcc::config::ExternalObject*) obj;
                    c->win_ext_binary.dll_name = value;
                },[](void *obj) -> string {
                    return ((mcc::config::ExternalObject*) obj)->win_ext_binary.dll_name;
                }),
            })
        },false),
        new cbu::StringBinarySection([](void *obj,auto value) { // parent directory
            cf *c = (cf*) obj;
            string str = value;
            c->has_parent_directory = !str.empty();
            if (!str.empty()) {
                c->parent_directory = str;
            }

        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            if (!c->has_parent_directory) return "";

            return c->parent_directory;
        }),
        new cbu::RepeatingBinarySection([](void *u,size_t *size,size_t *len) -> void* { // export types
            auto *obj = (cf*) u;
            *len = obj->export_types.size();
            *size = sizeof(mcc::config::ExportClass);

            if (*len == 0) return NULL;
            return obj->export_types.data();
        },[](void*) {},{
            new cbu::DataBinarySection([](void *u,void *d) {
                auto *obj = (cf*) u;
                auto *exp = (mcc::config::ExportClass*) d;

                obj->export_types.push_back(*exp);
            },[]() -> void* { return new mcc::config::ExportClass(); },[](void *u) { delete (mcc::config::ExportClass*) u; },{
                new cbu::U8BinarySection([](void *u,auto value) {
                    auto *obj = (mcc::config::ExportClass*) u;
                    obj->type = mcc::config::get_export_type_index(value);;
                },[](void *u) -> U8 {
                    auto *obj = (mcc::config::ExportClass*) u;
                    return U8(obj->type->index);
                }),
                new cbu::U8BinarySection([](void *u,auto value) {
                    auto *obj = (mcc::config::ExportClass*) u;
                    obj->platform = mcc::compiler::get_platform_index(value);
                },[](void *u) -> U8 {
                    auto *obj = (mcc::config::ExportClass*) u;
                    return U8(obj->platform->index);
                }),
                new cbu::U8BinarySection([](void *u,auto value) {
                    auto *obj = (mcc::config::ExportClass*) u;
                    obj->buildtype = mcc::compiler::get_build_type_index(value);
                },[](void *u) -> U8 {
                    auto *obj = (mcc::config::ExportClass*) u;
                    return U8(obj->buildtype->index);
                })
            })
        },false),
        new cbu::StringBinarySection([](void *obj,auto value) { // itchio username
            cf *c = (cf*) obj;
            c->itchio_username = value;
        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            return c->itchio_username;
        }),
        new cbu::StringBinarySection([](void *obj,auto value) { // itchio project
            cf *c = (cf*) obj;
            c->itchio_project = value;
        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            return c->itchio_project;
        }),
        new cbu::U32BinarySection([](void *obj,auto value) { // version major
            auto *c = (cf*) obj;
            c->version.major = value;
        },[](void *obj) -> U32 {
            cf *c = (cf*) obj;
            return c->version.major;
        }),
        new cbu::U32BinarySection([](void *obj,auto value) { // version minor
            auto *c = (cf*) obj;
            c->version.minor = value;
        },[](void *obj) -> U32 {
            cf *c = (cf*) obj;
            return c->version.minor;
        }),
        new cbu::U32BinarySection([](void *obj,auto value) { // version patch
            auto *c = (cf*) obj;
            c->version.patch = value;
        },[](void *obj) -> U32 {
            cf *c = (cf*) obj;
            return c->version.patch;
        }),
        new cbu::StringBinarySection([](void *obj,auto value) { // installer id
            cf *c = (cf*) obj;
            c->install_pkg_name = value;
        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            return c->install_pkg_name;
        }),
        new cbu::StringBinarySection([](void *obj,auto value) { // installer readable
            cf *c = (cf*) obj;
            c->install_pkg_readable = value;
        },[](void *obj) -> string {
            cf *c = (cf*) obj;
            return c->install_pkg_readable;
        }),
        new cbu::U32BinarySection([](void *obj,auto value) { // stamp
            auto *c = (cf*) obj;
            c->stamp = value;
        },[](void *obj) -> U32 {
            cf *c = (cf*) obj;
            return c->stamp;
        }),
    });
}

cf *ConfigFileFormat::load_config(fpath path) {
    Timer timer{main_clock};

    timer.set_baseline();
    cf *obj = new cf();
    obj->directory = path.parent_path();
    load_file_to_buffer(path);
    load_buffer_to_object(obj);
    cbu::log_debug(std::format("Reading config took {}",os_format_time(timer.previous_delta())));

    return obj;
}
void ConfigFileFormat::save_config(cf *obj) {
    if (obj->is_temp) return;
    if (!obj->modified) {
        cbu::log_verbose("Did not save config, no modifications detected");
        return;
    }
    obj->modified = false;
    fpath p = obj->directory / FNAME;

    load_object_to_buffer(obj);
    save_buffer_to_file(p);
}
