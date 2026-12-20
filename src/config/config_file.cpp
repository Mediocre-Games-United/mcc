// proceed with caution, ugly code warning

#include "base_types.hpp"
#include "config_file.hpp"
#include "cli.hpp"
#include "commands.hpp"
#include "config_commands_generic.hpp"
#include "config_commands_special.hpp"
#include "config_external_objects.hpp"
#include "config_file_format.hpp"
#include "file.hpp"
#include "install_obj.hpp"
#include "logger.hpp"
#include "binary.hpp"
#include "lsp_file.hpp"
#include "state.hpp"
#include <filesystem>
#include <format>
#include <system_error>
#include <unordered_set>
#include "base_string.hpp"
#include "vectormath.hpp"
#include "time.hpp"
#include "os.hpp"

using namespace mcc::config;


const ExportTypeStruct mcc::config::export_type_default = {0,"default"};
const ExportTypeStruct mcc::config::export_type_itchio = {1,"itchio"};
const ExportTypeStruct mcc::config::export_type_github = {2,"github"};
const ExportTypeStruct mcc::config::export_type_portable = {3,"portable"};
const ExportTypeStruct mcc::config::export_type_shared_headers = {4,"shared"};
const ExportTypeStruct mcc::config::export_type_bundle = {5,"bundle"};
const ExportTypeStruct mcc::config::export_type_installer = {6,"installer"};

static umap<U8,ExportType> *get_export_types_map() {
    static umap<U8,ExportType> map;

    return &map;
}
mcc::config::ExportTypeStruct::ExportTypeStruct(U8 index,const char *name) : compiler::BaseTypeStruct(index), name(name) {
    auto map = get_export_types_map();
    map->try_emplace(index,this);
}
ExportType mcc::config::get_export_type_index(U8 index) {
    auto map = get_export_types_map();

    if (!map->contains(index)) cbu::log_error(true,std::format("Export type index {} is invalid!",index));

    return map->at(index);
}

const SiProviderStruct mcc::config::si_provider_github{0,"github",si::ProviderType::GITHUB_RELEASES};
const SiTypeStruct mcc::config::si_type_shell_script{0,"shellscript",si::InstallType::SHELL_SCRIPT};


static umap<U8,SiProvider> *get_si_providers_map() {
    static umap<U8,SiProvider> map;

    return &map;
}
mcc::config::SiProviderStruct::SiProviderStruct(U8 index,const char *name,si::ProviderType type) : compiler::BaseTypeStruct(index), name(name), type(type) {
    auto map = get_si_providers_map();
    map->try_emplace(index,this);
}
SiProvider mcc::config::get_si_provider_index(U8 index) {
    auto map = get_si_providers_map();
    if (!map->contains(index)) cbu::log_error(true,std::format("SI provider index {} is invalid!",index));

    return map->at(index);
}

static umap<U8,SiType> *get_si_types_map() {
    static umap<U8,SiType> map;

    return &map;
}
mcc::config::SiTypeStruct::SiTypeStruct(U8 index,const char *name,si::InstallType type) : compiler::BaseTypeStruct(index), name(name), type(type) {
    auto map = get_si_types_map();
    map->try_emplace(index,this);
}
SiType mcc::config::get_si_type_index(U8 index) {
    auto map = get_si_types_map();
    if (!map->contains(index)) cbu::log_error(true,std::format("SI type index {} is invalid!",index));

    return map->at(index);
}

static umap<cbu::StringName,std::unordered_set<size_t>> duplicate_config_ids{};
static size_t find_available_config_id(cbu::StringName name) {
    if (!duplicate_config_ids.contains(name)) {
        duplicate_config_ids[name].insert(0);

        return 0;
    }

    size_t i = 0;
    while (true) {
        if (!duplicate_config_ids[name].contains(i)) {
            duplicate_config_ids[name].insert(i);
            break;
        }

        i ++;
    }

    return i;
}

string ConfigObject::get_name() {
    if (!duplicate_config_ids.contains(name) or duplicate_config_ids[name].size() <= 1) return name;

    return std::format("{}@{}",name,id);
}
void ConfigObject::register_name() {
    if (is_registered) return;

    is_registered = true;
    id = find_available_config_id(name);
}
void ConfigObject::remove_name() {
    if (!is_registered) return;
    if (!duplicate_config_ids.contains(name)) return;

    is_registered = false;
    duplicate_config_ids[name].erase(id);
    if (duplicate_config_ids[name].empty()) duplicate_config_ids.erase(name);
}
void ConfigObject::reload_config_from_file() {
    if (is_temp) return;

    cbu::log_debug("Reloading config from file...");
    if (!std::filesystem::exists(directory / FNAME)) {
        cbu::log_warn("Failed to reload config from file! File does not exist anymore");
        return;
    }

    auto fmt = ConfigFileFormat();
    ConfigObject *n = fmt.load_config(directory / FNAME);

    if (stamp >= n->stamp) {
        delete n;
        return;
    }
    hotswap(*n);
    update_config(this);

    delete n;
}

ConfigContainer *mcc::config::current_config = NULL;

using cf = ConfigObject;
static void scan_config();


class ConfigContainerFileFormatV1 : public cbu::BinaryFileVersion {
public:
    cbu::BinaryFileSection *get_sections() override {
        return new cbu::MainBinaryFileSection({
            new cbu::RepeatingBinarySection([](void *u,size_t *size,size_t *len) -> void* {
                auto *obj = (ConfigContainer*) u;
                *len = obj->loaded_configs.size();
                *size = sizeof(ConfigContainerDataBlock);

                ConfigContainerDataBlock *p = new ConfigContainerDataBlock[*len];
                for (size_t i = 0; i < obj->loaded_configs.size(); i ++) {
                    auto &cfg = obj->loaded_configs[i];
                    p[i].obj = cfg;
                    p[i].fpath = cfg->directory / FNAME;
                }

                return p;
            },[](void *obj) { delete[] (ConfigContainerDataBlock*) obj; },{
                new cbu::DataBinarySection([](void *u,void *d) { // config file path
                    auto *ct = (ConfigContainer*) u;
                    ct->pending_datablocks.push(new ConfigContainerDataBlock(*((ConfigContainerDataBlock*) d)));
                },[]() -> void* { return new ConfigContainerDataBlock(); },[](void *obj) { delete (ConfigContainerDataBlock*) obj; },{
                    new cbu::StringBinarySection([](void *obj,auto value) {
                        auto *db = (ConfigContainerDataBlock*) obj;
                        db->fpath = value;
                    },[](void *obj) -> string {
                        return ((ConfigContainerDataBlock*) obj)->fpath;
                    })
                })
            },false),
            new cbu::StringBinarySection([](void *obj,auto value) { // previous config
                ((ConfigContainer*) obj)->previous_config = value;
            },[](void *obj) -> string {
                return ((ConfigContainer*) obj)->previous_config;
            })
        });
    }
};

class ConfigContainerFileFormat : public cbu::BinaryFileFormat {
public:
    ConfigContainerFileFormat() : cbu::BinaryFileFormat({new ConfigContainerFileFormatV1()},"cfg_ctr") {};
    void load_configs() {
        ConfigContainer *ct = new ConfigContainer();
        load_file_to_buffer(cbu::resolve_path("user://configs.cfg_ctr"));
        load_buffer_to_object(ct);
        size_t config_count = 0;

        current_config = ct;
        auto fmt = ConfigFileFormat();
        while (!ct->pending_datablocks.empty()) {
            auto ref = ct->pending_datablocks.front();

            cbu::log_verbose(std::format("Loading config id {} at {}",config_count,ref->fpath));
            config_count += 1;

            if (std::filesystem::exists(ref->fpath)) {
                cf *cfg = fmt.load_config(ref->fpath);
                auto ex = find_config_by_path(cfg->directory,false);
                if (ex) {
                    cbu::log_verbose("Config exists!");
                    delete cfg;
                } else {
                    update_config(cfg);
                    link_config(cfg);
                }

            }

            delete ref;
            ct->pending_datablocks.pop();
        }
        cbu::log_debug(std::format("Loaded {} config files",config_count));
    }
    void save_configs() {
        load_object_to_buffer(current_config);
        save_buffer_to_file(cbu::resolve_path("user://configs.cfg_ctr"));
    }
};


static void scan_config() {
    cbu::log_verbose("Scanning local config file");
    auto fmt = ConfigContainerFileFormat();
    if (current_config) delete current_config;
    mcc::state::state_safe([]() {
        mcc::state::active_config = NULL;
    });

    fmt.load_configs();
    if (current_config->previous_config.empty()) return;
    set_file_current(current_config->previous_config);
}

bool mcc::config::link_config(ConfigObject *obj) {
    if (!current_config) return false;

    bool exists = false;
    for (auto &s : current_config->loaded_configs) {
        if (s->directory == obj->directory) {
            exists = true;
            break;
        }
    }
    if (exists) {
        cbu::log_debug("Config is already linked! Skipping...");
        return true;
    }

    obj->register_name();
    current_config->loaded_configs.push_back(obj);
    auto fmt = ConfigContainerFileFormat();
    fmt.save_configs();
    return true;
}

static bool subprojects_have_src_file(SourceFileObject &src,vector<cf*> &subconfigs) {
    for (auto &s : subconfigs) {
        for (auto &sr : s->source_files) {
            if (sr.name != src.name) continue;

            // cbu::log_verbose(std::format("Subproject {} src {} matches with t {}",s->get_name(),sr.name,src.name));
            return true;
        }
    }

    return false;
}
static bool subprojects_have_header_file(SourceFileObject &h,vector<cf*> &subconfigs) {
    for (auto &s : subconfigs) {
        for (auto &sr : s->source_files) {
            if (sr.name != h.name) continue;

            // cbu::log_verbose(std::format("Subproject {} header {} matches with t {}",s->get_name(),sr.name,h.name));
            return true;
        }
    }

    return false;
}
static bool testfiles_have_src_file(SourceFileObject &src,vector<SourceFileObject> &testfiles) {
    for (auto &t : testfiles) {
        if (src.name != t.name) continue;

        // cbu::log_verbose(std::format("Testfile {} matches with t {}",t.name,src.name));
        return true;
    }

    return false;
}

static bool subprojects_have_test_file(SourceFileObject &test,vector<cf*> &subconfigs) {
    for (auto &s : subconfigs) {
        for (auto &ts : s->test_files) {
            if (ts.name != test.name) continue;

            cbu::log_verbose(std::format("Subproject {} test {} matches with t {}",s->get_name(),ts.name,test.name));
            return true;
        }
    }

    return false;
}
static void config_recurse_src_files(vector<cf*> &subconfigs,SourceFileObject &main,SourceFileObject &test_main,vector<SourceFileObject> &sourcefiles,vector<SourceFileObject> &testfiles,fpath root,fpath path,bool parent_no_match = true) {
    bool no_match = parent_no_match;
    if (no_match) {
        for (auto &s : subconfigs) {
            if (path == s->directory) {
                no_match = false;
                break;
            }
        }
    }

    for (auto &s : cbu::iterate_dir(path)) {
        string nm = s.filename();
        if (std::filesystem::is_directory(s)) {
            if (nm == ".mcc" or nm == ".git" or nm == "pkgbuild" or nm == "latest") continue;

            config_recurse_src_files(subconfigs,main,test_main,sourcefiles,testfiles,root,s,no_match);
            continue;
        }
        if (!std::filesystem::is_regular_file(s)) continue;

        fpath p = std::filesystem::relative(s,root);
        if (nm == "unit_test_main.cpp") {
            if (test_main) continue;

            cbu::log_verbose(std::format("Found test main at {}",p));
            test_main = SourceFileObject{
                .path = p,
                .name = "unit_test_main"
            };
            continue;
        }
        if (nm.ends_with(".test.cpp")) {
            string name = s.stem();
            cbu::log_verbose(std::format("Found test file {} with name {}",p,name));

            bool file_exists = false;
            for (auto &sr : testfiles) {
                if (sr.path == p) {
                    file_exists = true;
                    break;
                }
            }
            if (file_exists) continue;
            if (!no_match) continue;

            testfiles.push_back(SourceFileObject{
                .path = p,
                .name = name
            });

            continue;
        }
        string ext = s.extension();
        if (ext == ".cpp") {
            string name = s.stem();

            // cbu::log_debug(std::format("Found source file {} with name {}",cbu::path_to_utf8(p),name));
            bool file_exists = false;
            for (auto &sr : sourcefiles) {
                if (sr.path == p) {
                    file_exists = true;
                    break;
                }
            }
            if (file_exists) {
                // cbu::log_debug("File already exists! Skipping...");
                continue;
            }
            if (name == "main") {
                if (main) continue;

                cbu::log_verbose(std::format("Found main at {}",s));
                main = SourceFileObject{
                    .path = p,
                    .name = name
                };
                continue;
            }
            if (!no_match) continue;
            sourcefiles.push_back(SourceFileObject{
                .path = p,
                .name = name
            });

            continue;
        }
    }
}
static void config_recurse_header_files(vector<cf*> &subconfigs,vector<SourceFileObject> &headerfiles,fpath root,fpath path) {
    for (auto &s : cbu::iterate_dir(path)) {
        string nm = s.filename();
        if (std::filesystem::is_directory(s)) {
            if (nm == ".mcc" or nm == ".git" or nm == "pkgbuild" or nm == "latest") continue;

            config_recurse_header_files(subconfigs,headerfiles,root,s);
            continue;
        }
        if (!std::filesystem::is_regular_file(s)) continue;

        fpath p = std::filesystem::relative(s,root);

        string ext = s.extension();
        if (ext == ".hpp" or ext == ".h") {
            string name = s.stem();

            // cbu::log_debug(std::format("Found header file {} with name {}",p,name));
            bool file_exists = false;
            for (auto &sr : headerfiles) {
                if (sr.path == p) {
                    file_exists = true;
                    break;
                }
            }
            if (file_exists) {
                // cbu::log_debug("File already exists! Skipping...");
                continue;
            }
            headerfiles.push_back(SourceFileObject{
                .path = p,
                .name = name
            });

            continue;
        }
    }
}
static void config_recurse_sub_projects(vector<cf*> &subconfigs,fpath path,fpath parent) {
    for (auto &s : cbu::iterate_dir(path)) {
        string nm = s.filename();
        if (std::filesystem::is_directory(s)) {
            if (nm == ".mcc" or nm == ".git" or nm == "pkgbuild" or nm == "latest") continue;

            config_recurse_sub_projects(subconfigs,s,parent);
            continue;
        }
        if (!std::filesystem::is_regular_file(s)) continue;
        if (s.filename() != FNAME) continue;
        std::error_code ec;
        if (std::filesystem::equivalent(s,parent,ec)) continue;
        if (ec) cbu::log_warn(ec.message());

        cbu::log_debug(std::format("Found subconfig {} at {}",FNAME,s));
        auto fmt = ConfigFileFormat();
        cf *cfg = fmt.load_config(s);

        bool found = false;
        for (auto &o : subconfigs) {
            if (o->directory != cfg->directory) continue;

            cbu::log_verbose("Subconfig already exists! Skipping...");
            found = true;
            delete cfg;
            break;
        }

        if (found) continue;

        auto ex = find_config_by_path(cfg->directory);
        if (ex) {
            cbu::log_verbose("Subconfig is already linked! Skipping...");
            delete cfg;

            cfg = ex;
        }
        update_config(cfg);

        link_config(cfg);
        subconfigs.push_back(cfg);

        continue;
    }
}
void mcc::config::update_config(cf *obj) {
    Timer timer2{main_clock};
    Timer timer{main_clock};

    timer.set_baseline();
    timer2.set_baseline();

    vector<cf*> subconfigs = obj->sub_projects;
    vector<SourceFileObject> sourcefiles = obj->source_files;
    vector<SourceFileObject> headerfiles = obj->header_files;
    vector<SourceFileObject> testfiles = obj->test_files;

    SourceFileObject main{};
    SourceFileObject test_main{};
    auto lpath = obj->directory / obj->src_directory;
    config_recurse_sub_projects(subconfigs,obj->directory,obj->directory / FNAME);

    fpath hpath = obj->directory / obj->src_directory;
    if (obj->has_parent_directory) hpath = obj->directory / obj->parent_directory;
    config_recurse_src_files(subconfigs,main,test_main,sourcefiles,testfiles,lpath,lpath);
    config_recurse_header_files(subconfigs,headerfiles,lpath,hpath);

    hpath = obj->directory;
    config_recurse_header_files(subconfigs,headerfiles,lpath,hpath);

    cbu::log_debug(std::format("Reading files took {}",os_format_time(timer2.previous_delta())));
    timer2.set_baseline();

    vector<SourceFileObject> source_proceed{};
    vector<SourceFileObject> test_proceed{};
    vector<SourceFileObject> header_proceed{};
    for (auto &s : subconfigs) update_config(s);
    for (auto &s : sourcefiles) {
        if (!std::filesystem::exists(lpath / s.path) or (subprojects_have_src_file(s,subconfigs) or testfiles_have_src_file(s,testfiles))) {
            // cbu::log_verbose(std::format("Skipping src {}",s.name));
            continue;
        }

        source_proceed.push_back(s);
    }
    for (auto &s : testfiles) {
        if (!std::filesystem::exists(lpath / s.path) or subprojects_have_test_file(s,subconfigs)) {
            // cbu::log_verbose(std::format("Skipping test {}",s.name));
            continue;
        }

        test_proceed.push_back(s);
    }
    for (auto &s : headerfiles) {
        if (!std::filesystem::exists(lpath / s.path)) {
            // cbu::log_verbose(std::format("Skipping header {}",s.name));
            continue;
        }

        header_proceed.push_back(s);
    }

    cbu::log_debug(std::format("Updating files took {}",os_format_time(timer2.previous_delta())));
    timer2.set_baseline();

    obj->source_files = source_proceed;
    obj->test_files = test_proceed;
    obj->header_files = header_proceed;

    obj->sub_projects = subconfigs;

    obj->main_source = main;
    obj->test_main_source = test_main;
    if (test_main) {
        for (auto &s : subconfigs) {
            fpath a = obj->directory / obj->src_directory / test_main.path;
            fpath r = std::filesystem::relative(a,s->directory / s->src_directory);

            s->test_main_source = test_main;
            s->test_main_source.path = r;
        }
    }

    // cbu::log_verbose(std::format("Test main {}@{}",obj->test_main_source.name,cbu::path_to_utf8(obj->test_main_source.path)));
    auto fmt = ConfigFileFormat();
    fmt.save_config(obj);

    mcc::lsp::generate_all_lsps_for_config(obj);
    cbu::log_debug(std::format("Updating config took {}",os_format_time(timer.previous_delta())));
}

void mcc::config::init() {
    scan_config();
}
U8 mcc::config::reload() {
    scan_config();

    return 0;
}
void mcc::config::background() {
    mcc::state::state_safe([]() {
        cf *cfg = mcc::state::active_config;
        if (!cfg) return;

        if (!cfg->is_temp) {
            cfg->reload_config_from_file();
        } else {
            update_config(cfg);
        }
    });
}


U8 mcc::config::cmd() {
    cbu::cli_output("Welcome to the config utility!");
    string cmd;
    while (true) {
        if (mcc::consume_interrupt()) return -1;

        cbu::cli_input("CONFIG: Enter command (h for help)");
        cmd = cbu::cli_get_string();

        bool has_new_project_prepath = false;
        fpath new_project_prepath;
        if (cmd == "h") {
            cbu::cli_output("[l] list configs\n[i] get info about a specific config\n[n] new config\n[e] edit existing\n[a] link existing config\n[q] quit config utility\n[s] set config as the active one for other commands\n[x] add external library to config\n[p] add parent directory such as for a subproject dependent on a parent config.h file\n[t] add export target to config\n[v] set config version\n[si] add Simple Installer types");
            continue;
        } if (cmd == "q") {
            cbu::cli_output("Exiting config utility...");
            break;
        } if (cmd == "l") {
            mcc::config_commands::list_configs_cmd();

            continue;
        } if (cmd == "i") {
            mcc::config_commands::list_config_cmd();

            continue;
        } if (cmd == "a") {
            mcc::config_commands::link_config_cmd();

            continue;
        } if (cmd == "p") {
            mcc::config_commands::config_parent_dir_cmd();

            continue;
        } if (cmd == "t") {
            mcc::config_commands::config_add_export_cmd();

            continue;
        } if (cmd == "si") {
            mcc::config_commands::config_add_si_cmd();

            continue;
        } if (cmd == "x") {
            mcc::config_commands::config_external_cmd();

            continue;
        } if (cmd == "n") {
            mcc::config_commands::new_config_cmd();

            continue;
        } if (cmd == "s") {
            if (!current_config) continue;
            cbu::cli_input("Enter config name to set current");
            string name = cbu::cli_get_string();

            set_name_current(name);

            continue;
        } if (cmd == "e") {
            mcc::config_commands::edit_config_cmd();

            continue;
        } if (cmd == "v") {
            mcc::config_commands::set_config_version_cmd();

            continue;
        }

        cbu::log_warn("Unknown config command");
    }

    return 0;
}
bool mcc::config::valid() {
    bool exists = false;
    mcc::state::state_safe([&exists]() {
        if (!mcc::state::active_config) return;

        exists = true;
        mcc::state::active_config->reload_config_from_file();
    });

    return exists;
}


static string last_config_name;
bool mcc::config::link_config_by_file(fpath path) {
    if (!std::filesystem::exists(path)) {
        cbu::log_error(false,"File does not exist");
        return false;
    } if (std::filesystem::is_directory(path)) {
        path = path / FNAME;
    } if (!std::filesystem::is_regular_file(path)) {
        cbu::log_error(false,"Path is not a file!");
        return false;
    } if (path.filename() != "project.mcc") {
        cbu::log_error(false,"According to our arbitrary restrictions, the file has to be called project.mcc to work :nerd:");
        return false;
    }

    auto ex = find_config_by_path(path.parent_path(),false);
    if (ex) {
        cbu::log_debug("Config is already loaded!");
        last_config_name = ex->get_name();

        return true;
    }

    auto fmt = ConfigFileFormat();
    cf *cfg = fmt.load_config(path);
    update_config(cfg);
    link_config(cfg);
    last_config_name = cfg->get_name();

    cbu::log_success(std::format("Found & loaded config {} succesfully",cfg->get_name()));
    return true;
}
bool mcc::config::set_file_current(fpath ppath) {
    bool s = link_config_by_file(ppath);
    if (!s) return false;

    return set_name_current(last_config_name);
}
bool mcc::config::set_name_current(string name) {
    auto obj = find_config_by_name(name);
    if (!obj) {
        cbu::log_warn(std::format("Project {} does not exist or is unlinked",name));
        return false;
    }

    mcc::state::state_safe([obj]() {
        mcc::state::active_config = obj;
        mcc::state::current_project = obj->directory;
    });

    current_config->previous_config = obj->directory / FNAME;
    auto fmt = ConfigContainerFileFormat();
    fmt.save_configs();
    cbu::log_success(std::format("Project {} at {} is now current",name,obj->directory));
    return true;
}
ConfigObject *mcc::config::find_config_by_name(string name) {
    for (auto &s : current_config->loaded_configs) {
        if (s->get_name() != name) continue;

        return s;
    }
    return NULL;
}
ConfigObject *mcc::config::find_config_by_path(fpath path,bool link_if_not_found) {
    for (auto &s : current_config->loaded_configs) {
        if (s->directory != path) continue;

        return s;
    }
    if (link_if_not_found) {
        bool res = link_config_by_file(path);

        if (!res) return NULL;
        return find_config_by_path(path,false);
    }

    return NULL;
}
