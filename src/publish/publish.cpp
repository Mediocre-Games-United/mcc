#include "publish.hpp"
#include "cli.hpp"
#include "compiler.hpp"
#include "config_file.hpp"
#include "file.hpp"
#include "install_obj.hpp"
#include "logger.hpp"
#include "packager.hpp"
#include "shell.hpp"
#include "base_string.hpp"
#include "version.hpp"
#include <filesystem>
#include <format>
#include <unordered_set>
#include "http.hpp"

static U8 push_itchio(mcc::config::ConfigObject *cfg,mcc::version::Version version,mcc::compiler::Platform pt,mcc::compiler::BuildType tp) {
    fpath export_path = mcc::compiler::get_export_path(cfg,&mcc::config::export_type_itchio,tp,pt,version);

    cbu::log_info(std::format("itchio export: {}",(export_path)));

    string cmd = std::format("butler push ./export/ {}/{}:{}-{} --userversion \"{}\"",cfg->itchio_username,cfg->itchio_project,pt->name,tp->name,mcc::version::get_version_string(version,"."));
    U8 code = cbu::run_shell_stream(export_path,cmd);
    if (code) {
        cbu::log_error(false,"Itch.io push failed!");
        return -1;
    }
    cbu::log_success("Succesfully pushed");

    return 0;
}
inline string get_github_pkg_display(mcc::config::ConfigObject *cfg,mcc::version::Version version,mcc::compiler::Platform pt) {
    return std::format("{}-release-{}-{}-x86_64.tar.gz",cfg->get_raw_name(),mcc::version::get_version_string(version,"."),pt->name);
}
static U8 publish_github(mcc::config::ConfigObject *cfg,mcc::version::Version version,vector<mcc::config::ExportClass> exp) {
    cbu::log_info("Finding repo");
    U8 code;

    string tag = mcc::version::get_version_string(version,".");

    code = cbu::run_shell_nocapture(cfg->directory,"gh repo view");
    if (code) {
        cbu::log_error(false,"No github repository found!");
        return -1;
    }
    code = cbu::run_shell_silent(cfg->directory,std::format("gh release view {}",tag));
    if (!code) {
        cbu::log_error(false,"Github release for this version already exists!");
        cbu::cli_input("Overwrite the existing release? (default false)");
        bool ans;
        cbu::cli_get_valid_bool(&ans,true);
        if (!ans) return -1;

        code = cbu::run_shell_nocapture(cfg->directory,std::format("gh release delete {} --yes",tag));
        if (code) {
            cbu::log_error(false,"Failed to delete old release");

            return -1;
        }
    }
    cbu::log_info("Creating the release");
    code = cbu::run_shell_nocapture(cfg->directory,std::format("gh release create {} --title {} --generate-notes --draft",tag,tag));
    if (code) {
        cbu::log_error(false,"Failed to create the github release");

        return -1;
    }

    string pkgs;
    string tmp = (mcc::compiler::get_temp_path(cfg));
    std::error_code ec;
    for (auto &e : exp) {
        fpath f = mcc::compiler::get_export_path(cfg,&mcc::config::export_type_github,e.buildtype,e.platform,version) / "github_archive.tar.gz";

        cbu::log_debug((f));
        string nm = get_github_pkg_display(cfg,version,e.platform);
        std::filesystem::copy_file(f,std::format("{}/{}",tmp,nm),std::filesystem::copy_options::overwrite_existing,ec);
        if (ec) cbu::log_warn(ec.message());

        pkgs += std::format(" {}/{}#'{}'",tmp,nm,nm);
    }

    cbu::log_info("Uploading files");
    code = cbu::run_shell_nocapture(cfg->directory,std::format("gh release upload {} {}",tag,pkgs));
    if (code) {
        cbu::log_error(false,"Failed to upload the packages");

        return -1;
    }

    cbu::log_success("Draft release created");
    return 0;
}

static vector<mcc::config::ExportClass> get_exps(mcc::config::ConfigObject *cfg,mcc::config::ExportType tp) {
    vector<mcc::config::ExportClass> exps{};
    for (auto &exp : cfg->export_types) {
        if (exp.type != tp) continue;

        exps.push_back(exp);
    }

    return exps;
}
static U8 push_itchio_all(mcc::config::ConfigObject *cfg,mcc::version::Version ver) {
    for (auto &c : get_exps(cfg,&mcc::config::export_type_itchio)) {
        U8 code = push_itchio(cfg,ver,c.platform,c.buildtype);
        if (code) return code;
    }

    return 0;
}
static const char *key_path = "user://si-key";
static U8 update_si(mcc::config::ConfigObject *cfg,mcc::version::Version ver) {
    fpath kpath = cbu::resolve_path(key_path);
    if (!kpath.exists()) {
        cbu::log_error(false,"si-key not found");
        return -1;
    }

    string authkey;
    if (!kpath.read(&authkey)) {
        cbu::log_error(false,"Failed to read si-key");
        return -1;
    }
    authkey.trim();

    cbu::HTTP::URI uri = cbu::HTTP::URI(cfg->si_server_url).append_path("v1");

    U8 code = -1;
    auto post_new = [uri,&code,cfg,ver,authkey]() {
        cbu::json js;
        si::DBJFormat fmt;
        umap<string,cbu::json::token> o;
        umap<string,cbu::json::token> v;
        v["major"].set_number(ver.major);
        v["minor"].set_number(ver.minor);
        v["patch"].set_number(ver.patch);

        o["version"].set_object(v);
        o["install_type"].set_number(int(cfg->si_type->type));
        o["provider_type"].set_number(int(cfg->si_provider->type));
        o["provider_username"].set_string(cfg->si_username);
        o["provider_target"].set_string(cfg->si_target);

        js.main.set_object(o);

        cbu::HTTP::PostRequest *req = new cbu::HTTP::PostRequest(uri.append_path(std::format("edit/{}",cfg->get_raw_name())),js.to_string());
        req->set_header("Authorization",std::format("Bearer {}",authkey));
        auto handle = cbu::HTTP::post(req,[&code](bool s,cbu::HTTP::Response res) {
            if (!s) {
                cbu::log_error(false,"Connection failed");
                code = -1;
                return;
            }
            if (res.response_code != 200) {
                cbu::log_error(false,std::format("Server responded with {} {}",res.response_code,res.body));
                code = -1;
                return;
            }

            cbu::log_success("Server reported success");
            code = 0;
            return;
        });

        cbu::HTTP::poll_sync(handle);
    };

    auto handle = cbu::HTTP::get(new cbu::HTTP::GetRequest(uri.append_path(std::format("version/{}",cfg->get_raw_name()))),[post_new,&code](bool s,cbu::HTTP::Response res) {
        if (!s) {
            cbu::log_error(false,"Connection failed");
            code = -1;
            return;
        }

        if (res.response_code == 404) {
            post_new();
            return;
        }
        if (res.response_code != 200) {
            cbu::log_error(false,std::format("Server responded with {} {}",res.response_code,res.body));
            code = -1;
            return;
        }

        post_new();
        return;
    });

    cbu::HTTP::poll_sync(handle);
    return code;
}

U8 mcc::publisher::publish_all(mcc::config::ConfigObject *cfg,bool noconfirm) {
    U8 code = mcc::packager::export_all(cfg);
    if (code) return code;

    auto &version = cfg->version;
    bool confirm;
    std::unordered_set<mcc::config::ExportType> unique{};
    for (auto &exp : cfg->export_types) {
        unique.insert(exp.type);
    }

    if (unique.contains(&mcc::config::export_type_itchio)) {
        if (!noconfirm) {
            cbu::cli_input("Publish to itch.io? (default false)");
            cbu::cli_get_valid_bool(&confirm,true);
            if (confirm) code = push_itchio_all(cfg,version);
        } else code = push_itchio_all(cfg,version);
    }
    if (code) return code;
    if (unique.contains(&mcc::config::export_type_github)) {
        if (!noconfirm) {
            cbu::cli_input("Publish to github? (default false)");
            cbu::cli_get_valid_bool(&confirm,true);
            if (confirm) code = publish_github(cfg,version,get_exps(cfg,&mcc::config::export_type_github));
        } else code = publish_github(cfg,version,get_exps(cfg,&mcc::config::export_type_github));
    }
    if (code) return code;
    if (cfg->has_si()) {
        if (!noconfirm) {
            cbu::cli_input("Update SI? (default false)");
            cbu::cli_get_valid_bool(&confirm,true);
            if (confirm) code = update_si(cfg,version);
        } else code = update_si(cfg,version);
    }
    if (code) return code;


    return 0;
}
