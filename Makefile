.PHONY: linux-sdk-image linux-sdk-image-push linux-sdk-run compile-release-linux compile-android-release compile-android-debug godot-version godot-build godot-bin docs compile watch-and-compile docs-site docs-server docs-install docs-pdf cleanup style-check style-fix compile-release-symbols
.DEFAULT_GOAL = compile-debug

# The Godot project the library is built into (its bin/libreloaded/) and whose addons/ CMake links
# the addon into - relative to this directory or absolute; a game with libreloaded as a submodule
# passes its own: make -C vendor/libreloaded compile-debug GODOT_PROJECT_DIR=$(CURDIR)
GODOT_PROJECT_DIR?=demo
# The plugins built into the library (their directories, each with its plugin.cmake): none for the
# core alone; libmaszyna and a game pass theirs: make compile-debug LIBRELOADED_PLUGINS=<path>
LIBRELOADED_PLUGINS?=
# The name the project ships the library under (CMakeLists.txt): libreloaded's own, or the project's -
# a game or a tool built of it: make compile-debug LIBRELOADED_LIBRARY_NAME=<name>
LIBRELOADED_LIBRARY_NAME?=libreloaded
CMAKE_PROJECT_ARGS=-DGODOT_PROJECT_DIR=$(GODOT_PROJECT_DIR) "-DLIBRELOADED_PLUGINS=$(LIBRELOADED_PLUGINS)" \
	-DLIBRELOADED_LIBRARY_NAME=$(LIBRELOADED_LIBRARY_NAME)
# A build's directories are its plugins' own (build-debug-<tag>, the core alone's build-debug): the
# games built on this checkout - each its plugins - build side by side instead of reconfiguring one
# directory in turn, and one build's objects never land in another's library
BUILD_TAG:=$(if $(LIBRELOADED_PLUGINS)$(filter-out libreloaded,$(LIBRELOADED_LIBRARY_NAME)),-$(shell printf '%s' "$(LIBRELOADED_PLUGINS)$(filter-out libreloaded,$(LIBRELOADED_LIBRARY_NAME))" | sha256sum | cut -c1-8))
# Every step of a build holds this checkout's lock: two builds at once wait for each other rather
# than write the same files (gnd-sfx's, a directory of the same plugins)
BUILD_LOCK=flock $(CURDIR)/.build.lock
# Compiled through ccache where the machine has one, gnd-sfx's build too; without it the same build,
# only slower. The paths are taken relative to the home directory and the working directory is left
# out of the hash, so that another checkout or build directory of the same code hits the same cache
ifneq ($(shell command -v ccache 2>/dev/null),)
export CMAKE_C_COMPILER_LAUNCHER?=ccache
export CMAKE_CXX_COMPILER_LAUNCHER?=ccache
export CCACHE_BASEDIR?=$(HOME)
export CCACHE_NOHASHDIR?=1
endif
CMAKE_BUILD_JOBS=$(shell cores=$$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1); if [ "$$cores" -gt 2 ]; then echo $$((cores - 2)); else echo 1; fi)
CLANG_TIDY_BUILD_DIR=build-clang-tidy
CLANG_TIDY_COMPILE_COMMANDS_FILE=$(CLANG_TIDY_BUILD_DIR)/compile_commands.json
CLANG_TIDY_BINDINGS_FILE=$(CLANG_TIDY_BUILD_DIR)/godot-cpp/gen/include/godot_cpp/classes/node.hpp
LIBRELOADED_DEBUG:=""
# The extension is built against double precision godot-cpp, so only a Godot built the same way
# can load it - a single precision binary dies with a glibc heap assertion while the module
# initialises. Override when your double precision build is named differently:
#   make compile-debug GODOT=godot-double
GODOT?=$(shell command -v godot-double >/dev/null && echo godot-double || echo godot)
CMAKE_GODOTCPP_API_VERSION=4.8
# f21961238's precision and API file: the double-precision API, dumped from $(GODOT) and never
# versioned; CMakeLists.txt binds it anyway (FORCE)
CMAKE_GODOTCPP_PRECISION=double
CMAKE_GODOTCPP_API_FILE=$(CURDIR)/extension_api.json
# The engine the library is built for: a release of MaSzyna-Reloaded/godot-reloaded, which builds
# Godot in double precision with its modules and patches - <version>-<commit>, moved here to take a
# newer one. A game exporting with it has to use exactly this one, since the export looks its
# template up by the version
GODOT_BUILD:=4.8-30a73eb8
GODOT_VERSION:=$(firstword $(subst -, ,$(GODOT_BUILD)))

# glibc is only forward compatible: a library or template linked against a rolling distribution's
# glibc (2.43-2.44 here) refuses to start on anything older - Ubuntu 22.04/24.04, Debian 12, Mint.
# The Linux release is therefore built in ci/docker/linux-sdk, Godot's own buildroot SDK
# (glibc 2.34). The checkout is mounted at its own path and the build runs as the host user, so
# the cmake cache and every output land exactly where a host build would put them; a game building
# into its own project mounts its checkout (LINUX_SDK_MOUNT), this one too when it is not inside
# it (the game's make libreloaded-local), and every plugin of LIBRELOADED_PLUGINS outside both (a
# plugin is a repository of its own).
# Published on ghcr.io and tagged by its Dockerfile: the CI pulls it rather than building it, and a
# changed Dockerfile is a new tag the CI builds once and publishes itself (make linux-sdk-image-push)
LINUX_SDK_IMAGE:=ghcr.io/maszyna-reloaded/linux-sdk:$(shell sha256sum ci/docker/linux-sdk/Dockerfile | cut -c1-12)
LINUX_SDK_MOUNT?=$(CURDIR)
LINUX_SDK_OWN_MOUNT:=$(if $(filter $(LINUX_SDK_MOUNT)/%,$(CURDIR)/.),,-v $(CURDIR):$(CURDIR))
LINUX_SDK_PLUGIN_DIRS=$(filter-out $(LINUX_SDK_MOUNT)/% $(CURDIR)/%,$(filter /%,$(subst ;, ,$(LIBRELOADED_PLUGINS))))
LINUX_SDK_PLUGIN_MOUNTS=$(foreach dir,$(LINUX_SDK_PLUGIN_DIRS),-v $(dir):$(dir))
# The host's ccache directory, mounted, so the container's builds reuse and fill the same cache; the
# checkouts are mounted at their own paths, so the same base directory holds in the container
CCACHE_DIR?=$(HOME)/.cache/ccache
# A container runs under Docker's init (tini), which hands Ctrl+C on to the whole process group of
# its command: the command itself, as PID 1, would ignore it and keep the container running
# GODOT_SCRIPT_ENCRYPTION_KEY, when set, is forwarded so the engine's scons bakes it into the
# release template (the project encrypts its PCK with the same key); unset, -e passes nothing
DOCKER_RUN:=docker run --rm --init -e TINI_KILL_PROCESS_GROUP=1 -e GODOT_SCRIPT_ENCRYPTION_KEY
LINUX_SDK_RUN=mkdir -p $(CCACHE_DIR) && $(BUILD_LOCK) $(DOCKER_RUN) --user $(shell id -u):$(shell id -g) \
    -v $(LINUX_SDK_MOUNT):$(LINUX_SDK_MOUNT) $(LINUX_SDK_OWN_MOUNT) $(LINUX_SDK_PLUGIN_MOUNTS) -e CCACHE_BASEDIR=$(HOME) -w $(CURDIR) -v $(CCACHE_DIR):/ccache -e CCACHE_DIR=/ccache \
    -e CMAKE_C_COMPILER_LAUNCHER=ccache -e CMAKE_CXX_COMPILER_LAUNCHER=ccache $(LINUX_SDK_IMAGE)
# The engine's files are fetched outside the checkout, one directory for every engine of this
# machine - a game's vendor/libreloaded, a plugin's, this one - so each is downloaded once;
# make -s godot-bin says where they are
GODOT_BUILDS_DIR?=$(HOME)/.cache/godot-builds
GODOT_BIN:=$(GODOT_BUILDS_DIR)/build-godot-$(GODOT_BUILD)/bin

#Helper for CLion so it would see generated bindings
generate-bindings: $(CMAKE_GODOTCPP_API_FILE)
	$(BUILD_LOCK) cmake -B cmake-build-debug -DGODOTCPP_PRECISION=$(CMAKE_GODOTCPP_PRECISION) -DGODOTCPP_CUSTOM_API_FILE=$(CMAKE_GODOTCPP_API_FILE)
	$(BUILD_LOCK) cmake --build cmake-build-debug --target generate_bindings


# Refreshes doc_classes/*.xml of libreloaded and of every plugin of LIBRELOADED_PLUGINS from the
# library built into GODOT_PROJECT_DIR - each class's XML goes to the repository declaring it
# (scripts/update-doc-classes)
docs:
	LIBRELOADED_PLUGINS="$(LIBRELOADED_PLUGINS)" scripts/update-doc-classes $(GODOT) $(GODOT_PROJECT_DIR)


cleanup:
	rm -rf bin
	rm -rf demo/bin
	rm -rf demo/addons/gut


cleanup-build-debug:
	rm -rf build-debug$(BUILD_TAG)


cleanup-build-release:
	rm -rf build-release$(BUILD_TAG)


cleanup-builds: cleanup-build-debug cleanup-build-release
	

# gnd-sfx, the sound addon the project links (CMakeLists.txt, reloaded_link_addon), is a GDExtension of
# its own: its library is built by its own Makefile, in this library's precision, beside every build
# of this one
GND_SFX_MAKE=$(BUILD_LOCK) $(MAKE) -C vendor/gnd-sfx PRECISION=double GODOT=$(GODOT)

compile-debug: $(CLANG_TIDY_COMPILE_COMMANDS_FILE) $(CLANG_TIDY_BINDINGS_FILE)
	$(BUILD_LOCK) cmake -B build-debug$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) -DCMAKE_BUILD_TYPE=Debug -DGODOTCPP_TARGET=template_debug -DLIBRELOADED_DEBUG=$(LIBRELOADED_DEBUG) -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION)
	$(BUILD_LOCK) cmake --build build-debug$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)
	$(GND_SFX_MAKE) compile-debug


compile-release:
	$(BUILD_LOCK) cmake -B build-release$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) -DCMAKE_BUILD_TYPE=Release -DGODOTCPP_TARGET=template_release -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION)
	$(BUILD_LOCK) cmake --build build-release$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)
	$(GND_SFX_MAKE) compile-release


# Optimized, but still the template_debug library the editor loads - the one to profile on.
# compile-debug builds the vendored Mover at -O0, which makes the physics several times slower
# than it is in a shipped build and sends any frame-time investigation after the wrong subsystem.
# Overwrites the same .so as compile-debug; run that to go back.
compile-profiling:
	$(BUILD_LOCK) cmake -B build-profiling$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGODOTCPP_TARGET=template_debug -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION)
	$(BUILD_LOCK) cmake --build build-profiling$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)


# A shipped build that keeps its symbols, for turning a core dump into names. The switch that
# matters is the build type, not a flag of ours: godot-cpp links with -s unless DEBUG_SYMBOLS is
# on (its cmake/common_compiler_flags.cmake), and DEBUG_SYMBOLS is Debug or RelWithDebInfo. The
# price is -O2 instead of -O3, so this build is for diagnosing a crash and not for measuring frame
# times. It writes the same library as compile-release, so rebuild that one afterwards.
compile-release-symbols:
	$(BUILD_LOCK) cmake -B build-release-symbols$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGODOTCPP_TARGET=template_release -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION)
	$(BUILD_LOCK) cmake --build build-release-symbols$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)


compile-all: compile-debug compile-release


cross-compile-release: compile-release compile-windows-release


cross-compile-debug: $(CLANG_TIDY_COMPILE_COMMANDS_FILE) $(CLANG_TIDY_BINDINGS_FILE)
	$(BUILD_LOCK) cmake -B build-linux64-debug$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) \
          -DCMAKE_BUILD_TYPE=Debug \
          -DGODOTCPP_TARGET="template_debug" \
          -DLIBRELOADED_DEBUG=ON \
          -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION)
	$(BUILD_LOCK) cmake --build build-linux64-debug$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)
	$(BUILD_LOCK) cmake -B build-win64-debug$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) \
          -DCMAKE_BUILD_TYPE=Debug \
          -DGODOTCPP_TARGET="template_debug" \
          -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION) \
          -DGODOTCPP_PRECISION=$(CMAKE_GODOTCPP_PRECISION) -DGODOTCPP_CUSTOM_API_FILE=$(CMAKE_GODOTCPP_API_FILE) \
          -DGODOTCPP_PLATFORM=windows \
          -DCMAKE_SYSTEM_NAME=Windows \
          -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
          -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
          -DCMAKE_SIZEOF_VOID_P=8
	$(BUILD_LOCK) cmake --build build-win64-debug$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)


compile-windows-debug:
	$(BUILD_LOCK) cmake -B build-win64-debug$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) \
          -DCMAKE_BUILD_TYPE=Debug \
          -DGODOTCPP_TARGET="template_debug" \
          -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION) \
          -DGODOTCPP_PLATFORM=windows \
          -DCMAKE_SYSTEM_NAME=Windows \
          -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
          -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
          -DCMAKE_SIZEOF_VOID_P=8
	$(BUILD_LOCK) cmake --build build-win64-debug$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)


compile-windows-release:
	$(BUILD_LOCK) cmake -B build-win64-release$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) \
          -DCMAKE_BUILD_TYPE=Release \
          -DGODOTCPP_TARGET="template_release" \
          -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION) \
          -DGODOTCPP_PLATFORM=windows \
          -DCMAKE_SYSTEM_NAME=Windows \
          -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
          -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
          -DCMAKE_SIZEOF_VOID_P=8
	$(BUILD_LOCK) cmake --build build-win64-release$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)
	$(GND_SFX_MAKE) compile-windows-release


# Any NDK will do for a GDExtension; GitHub's runners carry one in ANDROID_NDK_LATEST_HOME
ANDROID_NDK_ROOT?=$(ANDROID_NDK_LATEST_HOME)

compile-android-debug:
	$(BUILD_LOCK) cmake -B build-android-debug$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) -DCMAKE_BUILD_TYPE=Debug -DGODOTCPP_TARGET=template_debug -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION) -DGODOTCPP_PLATFORM=android -DANDROID_NDK_ROOT=$(ANDROID_NDK_ROOT)
	$(BUILD_LOCK) cmake --build build-android-debug$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)
	$(GND_SFX_MAKE) compile-android-debug


compile-android-release:
	$(BUILD_LOCK) cmake -B build-android-release$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) -DCMAKE_BUILD_TYPE=Release -DGODOTCPP_TARGET=template_release -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION) -DGODOTCPP_PLATFORM=android -DANDROID_NDK_ROOT=$(ANDROID_NDK_ROOT)
	$(BUILD_LOCK) cmake --build build-android-release$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)
	$(GND_SFX_MAKE) compile-android-release


linux-sdk-image:
	docker image inspect $(LINUX_SDK_IMAGE) > /dev/null 2>&1 || docker pull -q $(LINUX_SDK_IMAGE) \
	    || docker build -q -t $(LINUX_SDK_IMAGE) ci/docker/linux-sdk


linux-sdk-image-push: linux-sdk-image
	docker push $(LINUX_SDK_IMAGE)



# The SDK container has no Godot, so the API the build binds against is dumped on the host first
$(CMAKE_GODOTCPP_API_FILE):
	cd $(CURDIR) && $(GODOT) --headless --dump-extension-api


compile-release-linux: $(CMAKE_GODOTCPP_API_FILE) linux-sdk-image
	$(LINUX_SDK_RUN) sh -c 'cmake -B build-release-linux$(BUILD_TAG) $(CMAKE_PROJECT_ARGS) -DCMAKE_BUILD_TYPE=Release -DGODOTCPP_TARGET=template_release -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION) && cmake --build build-release-linux$(BUILD_TAG) --parallel $(CMAKE_BUILD_JOBS)'
	$(GND_SFX_MAKE) compile-release-linux


# A command run in the Linux SDK container, with the checkouts of LIBRELOADED_PLUGINS mounted - for
# a plugin's own builds made on the release's glibc: make linux-sdk-run LINUX_SDK_COMMAND=<command>
linux-sdk-run: linux-sdk-image
	$(if $(LINUX_SDK_COMMAND),,$(error Which command? make linux-sdk-run LINUX_SDK_COMMAND=<command>))
	$(LINUX_SDK_RUN) $(LINUX_SDK_COMMAND)


# The engine is built by godot-reloaded alone; a checkout only fetches the files of its release
# (ci/fetch-godot.sh). The CI does it before every run that needs Godot
godot-version:
	@echo $(GODOT_VERSION)


# The engine's build: the release of godot-reloaded it is (GODOT_BUILD)
godot-build:
	@echo $(GODOT_BUILD)


# Where the engine's files are fetched to (GODOT_BIN) - what a game installs its templates from
godot-bin:
	@echo $(GODOT_BIN)


# A file of the engine's release, fetched and installed where Godot looks it up
$(GODOT_BIN)/%:
	ci/fetch-godot.sh $*


# The site of DOCS_SOURCE - libreloaded or a plugin of LIBRELOADED_PLUGINS: its docs/ and the
# class reference of libreloaded and the plugins, as the library is built with them
# (scripts/make-docs-site, make-api-docs) - assembled into DOCS_BUILD_DIR, not versioned. A plugin
# passes its own: make -C vendor/libreloaded docs-site LIBRELOADED_PLUGINS=<path>
# DOCS_SOURCE=<plugin> DOCS_BUILD_DIR=$(CURDIR)/build-docs
DOCS_BUILD_DIR?=$(CURDIR)/build-docs
DOCS_SITE_DIR=$(DOCS_BUILD_DIR)/site
DOCS_SOURCE?=libreloaded
docs-site:
	LIBRELOADED_PLUGINS="$(LIBRELOADED_PLUGINS)" scripts/make-docs-site $(DOCS_SITE_DIR) $(DOCS_SOURCE)


docs-install:
	cd docs && make install


# Assembles the site and serves it under the source's name, as GitHub Pages serves its repository;
# without Ruby on the host, Jekyll runs in Docker
docs-server: docs-site
	$(MAKE) -C docs runserver SITE=$(DOCS_SITE_DIR) BASEURL=/$(DOCS_SOURCE)


# The site as one PDF: the home page, the guides in the order of its menu and the class reference
# (scripts/make-docs-book). The diagrams are drawn by mermaid-cli and the book typeset by pandoc
# with XeLaTeX, both in Docker, as the host user so that DOCS_BUILD_DIR stays the host's
DOCS_BOOK_DIR=$(DOCS_BUILD_DIR)/book
DOCS_PDF=$(DOCS_BUILD_DIR)/reloaded-docs.pdf
DOCS_PANDOC_IMAGE:=pandoc/extra:3.7
DOCS_MERMAID_IMAGE:=minlag/mermaid-cli:11.4.2
DOCS_DOCKER_RUN=$(DOCKER_RUN) --user "$(shell id -u):$(shell id -g)" -v "$(CURDIR):$(CURDIR)" \
	-v "$(DOCS_BUILD_DIR):$(DOCS_BUILD_DIR)" -w $(DOCS_BUILD_DIR)
docs-pdf: docs-site
	rm -rf $(DOCS_BOOK_DIR)
	mkdir -p $(DOCS_BOOK_DIR)
	scripts/make-docs-book $(DOCS_SITE_DIR) $(DOCS_BOOK_DIR)
	for diagram in $(DOCS_BOOK_DIR)/*.mmd; do \
		$(DOCS_DOCKER_RUN) $(DOCS_MERMAID_IMAGE) -q -b white -s 2 -i "$$diagram" -o "$${diagram%.mmd}.png" || exit 1; \
	done
	$(DOCS_DOCKER_RUN) $(DOCS_PANDOC_IMAGE) $(DOCS_BOOK_DIR)/book.md --metadata-file=$(CURDIR)/scripts/docs-pdf.yaml \
		--resource-path=$(DOCS_BOOK_DIR):$(DOCS_SITE_DIR) --pdf-engine=xelatex --toc --toc-depth=2 \
		--top-level-division=chapter -o $(DOCS_PDF)
	@echo "Documentation: $(DOCS_PDF)"


watch-and-compile:
	sh scripts/autocompile.sh


$(CLANG_TIDY_COMPILE_COMMANDS_FILE): $(CMAKE_GODOTCPP_API_FILE)
	@echo "Style: configuring clang-tidy database..." && \
	$(BUILD_LOCK) cmake --log-level=ERROR -S . -B $(CLANG_TIDY_BUILD_DIR) -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DGODOTCPP_API_VERSION=$(CMAKE_GODOTCPP_API_VERSION) "-DLIBRELOADED_PLUGINS=$(LIBRELOADED_PLUGINS)" "-DGODOT_PROJECT_DIR=$(GODOT_PROJECT_DIR)" -DLIBRELOADED_WRITE_GDEXTENSION=OFF

$(CLANG_TIDY_BINDINGS_FILE): $(CLANG_TIDY_BUILD_DIR)/CMakeCache.txt
	@echo "Style: generating clang-tidy bindings..." && \
	$(BUILD_LOCK) cmake --build $(CLANG_TIDY_BUILD_DIR) --target generate_bindings

style-check: $(CLANG_TIDY_COMPILE_COMMANDS_FILE) $(CLANG_TIDY_BINDINGS_FILE)
	@LIBRELOADED_PLUGINS="$(LIBRELOADED_PLUGINS)" scripts/style-check $(STYLE_FILE)


style-fix:
	@LIBRELOADED_PLUGINS="$(LIBRELOADED_PLUGINS)" scripts/style-fix $(STYLE_FILE)

# A staged script or shader goes in with its .uid (scripts/check-staged-uids)
.PHONY: check-staged-uids install-git-hooks
check-staged-uids:
	@scripts/check-staged-uids

# The repository's hooks (scripts/git-hooks): pre-commit runs check-staged-uids
install-git-hooks:
	git config core.hooksPath scripts/git-hooks

docker-build-tests:
	docker build -t godot-tests .


docker-run-tests: docker-build-tests
	$(DOCKER_RUN) godot-tests


run-tests: compile-debug
	godot-double --path demo --headless -s addons/gut/gut_cmdln.gd -gdir=res://tests/ -gexit
