#pragma once

#include "base_string.hpp"
#include "install_obj.hpp"

namespace mcc::version {
    struct Version {
        Version(size_t major,size_t minor,size_t patch) : major(major), minor(minor), patch(patch) {}
        size_t major;
        size_t minor;
        size_t patch;

        string git_commit = "none";
        string build_date = "never";

        inline operator si::Version() const {
            return si::Version(major,minor,patch);
        }
    };

    string get_version_string(Version &vr,string sep);
    string get_build_string(Version &vr);
}
