struct ZPackage {
    string repo;
    string version;
};

map<string, ZPackage> packages = {
    {"lvgl", {"lvgl/lvgl", "v9.2.2"}},
    {"raylib", {"raysan5/raylib", ""}},
    {"glfw", {"glfw/glfw", ""}},
    {"sdl", {"libsdl-org/SDL", ""}},
    {"imgui", {"ocornut/imgui", ""}},
    {"nuklear", {"Immediate-Mode-UI/Nuklear", ""}},
    {"stb", {"nothings/stb", ""}},
    {"fmt", {"fmtlib/fmt", ""}},
    {"json", {"nlohmann/json", ""}},
    {"curl", {"curl/curl", ""}},
    {"zlib", {"madler/zlib", ""}},
    {"littlefs", {"littlefs-project/littlefs", ""}},
    {"lwip", {"lwip-tcpip/lwip", ""}},
    {"miniz", {"richgel999/miniz", ""}},
    {"sqlite", {"sqlite/sqlite", ""}},
    {"freetype", {"freetype/freetype", ""}},
    {"box2d", {"erincatto/box2d", ""}},
    {"assimp", {"assimp/assimp", ""}}
};

void zpm_load_registry() {
    ifstream f(library_dir().parent_path() / "registry.txt");
    string name, repo, version;

    while (f >> name >> repo >> version) {
        packages[name] = {
            repo, version == "-" ? "" : version
        };
    }
}

bool zpm_valid(string name) {
    return regex_match(name,
        regex("[A-Za-z0-9_][A-Za-z0-9_.-]*"))
        && name != "." && name != "..";
}

bool zpm_repo_valid(string repo) {
    return regex_match(repo,
        regex("[A-Za-z0-9_-]+/[A-Za-z0-9_.-]+"))
        && repo.substr(repo.find('/') + 1) != ".."
        && repo.substr(repo.find('/') + 1) != ".";
}

int zpm(const vector<string>& a) {
    if (a.empty()) return -1;

    zpm_load_registry();

    string action = a[0];
    auto root = library_dir();

    if (action == "list" && a.size() == 1) {
        fs::create_directories(root);

        for (auto& p : fs::directory_iterator(root))
            cout << p.path().filename().string() << '\n';

        auto py = library_dir().parent_path() / "python/bin/python3";
        if (fs::exists(py)) {
            cout << "-- python (" << py.parent_path().parent_path().string() << ") --\n";
            cmd(q(py.string()) + " -m pip list --format=freeze --local 2>/dev/null");
        }
        return 0;
    }

    if (action == "search" && a.size() == 2) {
        for (auto& [name, p] : packages)
            if (name.find(a[1]) != string::npos ||
                p.repo.find(a[1]) != string::npos)
                cout << name << " - " << p.repo << '\n';

        return 0;
    }

    if (action == "update" && a.size() == 2
        && a[1] == "--all") {
        fs::create_directories(root);
        int status = 0;

        for (auto& p : fs::directory_iterator(root))
            if (!fs::is_symlink(p.path()) &&
                fs::is_directory(p.path()/".git"))
                if (cmd("git -C " + q(p.path().string())
                    + " pull --ff-only"))
                    status = 1;

        return status;
    }

    if (action != "install" && action != "uninstall"
        && action != "update" && action != "info")
        return -1;

    // zl install py:numpy  /  zl uninstall py:numpy  /  zl info py:numpy
    if (a.size() == 2 && a[1].rfind("py:", 0) == 0) {
        string pkg = a[1].substr(3);
        if (!regex_match(pkg, regex("[A-Za-z0-9_.\\[\\],<>=!~-]+")))
            throw runtime_error("Invalid Python package");
        string env = getenv("ZL_PYTHON_ENV") ? getenv("ZL_PYTHON_ENV") : (library_dir().parent_path() / "python").string();
        string py = env + "/bin/python3";
        if (action == "install" || action == "update") {
            if (!fs::exists(py) && cmd("python3 -m venv --system-site-packages " + q(env)))
                throw runtime_error("python3 -m venv failed (is Python 3 installed?)");
            return cmd(q(py) + " -m pip install " + string(action == "update" ? "--upgrade " : "") + q(pkg));
        }
        if (!fs::exists(py)) throw runtime_error("No Python packages installed yet");
        if (action == "uninstall") return cmd(q(py) + " -m pip uninstall -y " + q(pkg));
        return cmd(q(py) + " -m pip show " + q(pkg));
    }

    // zl install cpp:sqlite  (Homebrew on Mac, apt on Linux)  -  then #import { c:sqlite3 }
    if (a.size() == 2 && (a[1].rfind("cpp:", 0) == 0 || a[1].rfind("c:", 0) == 0)
        && a[1].find("github:") == string::npos) {
        string pkg = a[1].substr(a[1].find(':') + 1);
        if (!regex_match(pkg, regex("[A-Za-z0-9_+.@-]+")))
            throw runtime_error("Invalid C/C++ package");
        bool mac = cmd("test \"$(uname)\" = Darwin") == 0;
        if (mac) {
            if (cmd("command -v brew >/dev/null 2>&1"))
                throw runtime_error("Homebrew is needed: https://brew.sh");
            string verb = action == "install" ? "install" : action == "update" ? "upgrade" : action == "uninstall" ? "uninstall" : "info";
            return cmd("brew " + verb + " " + q(pkg));
        }
        if (action == "info") return cmd("apt-cache show " + q("lib" + pkg + "-dev") + " 2>/dev/null || apt-cache show " + q(pkg));
        string verb = action == "uninstall" ? "remove" : "install";
        return cmd("sudo apt-get " + verb + " -y " + q("lib" + pkg + "-dev") + " || sudo apt-get " + verb + " -y " + q(pkg));
    }

    if (a.size() != 2)
        throw runtime_error("Expected package name");

    string name = a[1];
    string version, repo;

    auto at = name.find('@');

    if (at != string::npos) {
        version = name.substr(at + 1);
        name = name.substr(0, at);
    }

    if (name.rfind("cpp:github:", 0) == 0 || name.rfind("c:github:", 0) == 0)
        name = name.substr(name.find(':') + 1);

    if (name.rfind("github:", 0) == 0) {
        repo = name.substr(7);

        if (!zpm_repo_valid(repo))
            throw runtime_error("Invalid GitHub repository");

        name = repo.substr(repo.find('/') + 1);
    }
    else if (packages.count(name)) {
        repo = packages.at(name).repo;

        if (version.empty())
            version = packages.at(name).version;
    }

    if (!zpm_valid(name))
        throw runtime_error("Invalid package name");

    if (!repo.empty() && !zpm_repo_valid(repo))
        throw runtime_error("Invalid repository");

    if (!version.empty() &&
        !zpm_valid(version))
        throw runtime_error("Invalid version");

    auto dest = root / name;
    auto source = root / (name + ".zl");

    if (action == "info") {
        cout << "Package: " << name << '\n'
             << "Repository: " << repo << '\n'
             << "Version: " << version << '\n'
             << "Installed: "
             << (fs::exists(dest) || fs::exists(source)
                 ? "yes" : "no") << '\n';

        return 0;
    }

    if (action == "uninstall") {
        if (fs::is_symlink(dest) || fs::is_symlink(source))
            throw runtime_error("Refusing symlink");

        if (fs::is_directory(dest / ".git"))
            fs::remove_all(dest);
        else if (fs::is_regular_file(source))
            fs::remove(source);
        else
            throw runtime_error("Package not installed");

        cout << "Removed " << name << '\n';
        return 0;
    }

    if (action == "update") {
        if (fs::is_symlink(dest) ||
            !fs::is_directory(dest / ".git"))
            throw runtime_error("Git package not installed");

        return cmd("git -C " + q(dest.string())
            + " pull --ff-only");
    }

    if (repo.empty()) {
        if (!version.empty())
            throw runtime_error("Versioned source packages not supported");

        try {
            cout << install_library(name) << '\n';
            return 0;
        } catch (exception& e) {
            // not a ZL library: maybe it is a Python package (ursina, numpy, requests ...)
            if (cmd("curl -sf -o /dev/null --max-time 15 " + q("https://pypi.org/pypi/" + name + "/json")) == 0) {
                cout << name << " is a Python package: installing it with pip (use it with #import { py:" << name << " })\n";
                vector<string> b = {"install", "py:" + name};
                return zpm(b);
            }
            throw runtime_error(string(e.what()) + "\n  not found on PyPI either; try: zl install py:NAME, zl install cpp:NAME or zl install github:user/repo");
        }
    }

    fs::create_directories(root);

    if (fs::exists(dest) || fs::is_symlink(dest)) {
        cout << "Package directory already exists: "
             << dest << '\n';
        return 0;
    }

    string command = "git clone --depth 1 ";

    if (!version.empty())
        command += "--branch " + q(version) + " ";

    command += q("https://github.com/" + repo + ".git")
               + " " + q(dest.string());

    return cmd(command);
}
