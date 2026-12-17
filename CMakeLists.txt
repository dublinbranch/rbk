cmake_minimum_required(VERSION 4.2)
project(rbk VERSION 1.0.0 LANGUAGES CXX)

include(GNUInstallDirs)

# Out-of-source builds only. Standalone workflow uses build/ next to this repo (CMakePresets.json default).
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
        "In-source configures are not supported (they pollute the source tree).\n"
        "Put generated files under the build directory — convention is ./build next to the repo:\n"
        "  cmake --preset default\n"
        "  cmake --build build\n"
        "Or equivalently:\n"
        "  cmake -B build\n"
        "  cmake --build build"
    )
endif()

# ── Options ──────────────────────────────────────────────────────────────────
option(RBK_WITH_BOOST_BEAST  "Boost.Beast HTTP server + router"       OFF)
option(RBK_WITH_BOOST_MYSQL  "Boost.MySQL (separate compilation)"     OFF)
option(RBK_WITH_ASAN         "AddressSanitizer"                       OFF)
option(RBK_WITH_JEMALLOC     "jemalloc allocator"                     OFF)
option(RBK_WITH_SODIUM       "libsodium crypto"                       OFF)
option(RBK_WITH_ARGON2       "Argon2id + crypt_r password hashing"    OFF)
option(RBK_WITH_SSL          "OpenSSL + TOTP"                         OFF)
option(RBK_WITH_REPROC       "reproc process launcher"                OFF)
option(RBK_WITH_ZIPPER       "libzip"                                 OFF)
option(RBK_WITH_MAXMIND      "MaxMind GeoIP"                          OFF)
option(RBK_WITH_MINCURL      "libcurl wrapper"                        OFF)
option(RBK_WITH_MAILFETCHER  "IMAP mail fetcher (requires RBK_WITH_MINCURL)" OFF)
option(RBK_WITH_CLICKHOUSE   "ClickHouse http client (requires RBK_WITH_MINCURL)" OFF)
option(RBK_WITH_QRCODE       "QR code generation"                     OFF)
option(RBK_WITH_RAPIDJSON    "Deprecated: rapidjson + JSON/ (JSafe, JSONReader)" OFF)
option(RBK_WITH_APCU         "APCu-style in-memory caching"           OFF)
option(RBK_WITH_QT_NETWORK   "Qt Network extras (SpaceShipOP)"        OFF)
option(RBK_WITH_GIT_TRICK    "Re-embed git info on every build"       OFF)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    option(RBK_BUILD_TESTS "Build rbk unit tests (Boost.Test)" ON)
else()
    option(RBK_BUILD_TESTS "Build rbk unit tests (Boost.Test)" OFF)
endif()

# ── Mutual exclusion ────────────────────────────────────────────────────────
if(RBK_WITH_ASAN AND RBK_WITH_JEMALLOC)
    message(FATAL_ERROR "RBK_WITH_ASAN and RBK_WITH_JEMALLOC cannot be used together -- ASan replaces malloc")
endif()
if(RBK_WITH_MAILFETCHER AND NOT RBK_WITH_MINCURL)
    message(FATAL_ERROR "RBK_WITH_MAILFETCHER requires RBK_WITH_MINCURL")
endif()

# ── Qt location ─────────────────────────────────────────────────────────────
# Prefer CMAKE_PREFIX_PATH on your top-level project configure (same Qt for the
# main app and add_subdirectory(rbk)). When configuring rbk standalone, default
# RBK_QT_PREFIX matches a typical Linux Qt installer kit (bin/qmake under prefix).
set(RBK_QT_PREFIX_DEFAULT "")
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(RBK_QT_PREFIX_DEFAULT "/opt/Qt/6.8.3/gcc_64")
endif()
set(RBK_QT_PREFIX "${RBK_QT_PREFIX_DEFAULT}" CACHE PATH
    "Prepend to CMAKE_PREFIX_PATH for find_package(Qt6). Empty: do not prepend. Default when configuring rbk alone: /opt/Qt/6.8.3/gcc_64."
)
unset(RBK_QT_PREFIX_DEFAULT)
if(RBK_QT_PREFIX)
    list(PREPEND CMAKE_PREFIX_PATH "${RBK_QT_PREFIX}")
endif()

# ── Find dependencies ───────────────────────────────────────────────────────
find_package(Qt6 QUIET COMPONENTS Core)
if(NOT Qt6_FOUND)
    message(FATAL_ERROR
        "Qt6 Core was not found.\n"
        "  Set CMAKE_PREFIX_PATH to your Qt kit (the directory that contains lib/cmake/Qt6/;\n"
        "  qmake is at <prefix>/bin/qmake). Use the same prefix for your main project;\n"
        "  add_subdirectory(rbk) inherits it.\n"
        "  Example:\n"
        "      cmake -B build -S . -DCMAKE_PREFIX_PATH=/opt/Qt/6.8.3/gcc_64\n"
        "  Or set -DRBK_QT_PREFIX=... (default for standalone configure: /opt/Qt/6.8.3/gcc_64).\n"
        "  If a system Qt6 is installed and discoverable, use -DRBK_QT_PREFIX= or clear the cache entry."
    )
endif()
if(RBK_BUILD_TESTS)
    find_package(Boost 1.83 REQUIRED COMPONENTS charconv unit_test_framework)
else()
    find_package(Boost 1.83 REQUIRED COMPONENTS charconv)
endif()
find_package(fmt REQUIRED)

include(FindPkgConfig)
pkg_check_modules(MARIADB REQUIRED IMPORTED_TARGET libmariadb)

if(RBK_WITH_SODIUM)
    pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
endif()

if(RBK_WITH_ARGON2)
    pkg_check_modules(ARGON2 REQUIRED IMPORTED_TARGET libargon2)
    pkg_check_modules(LIBCRYPT REQUIRED IMPORTED_TARGET libcrypt)
endif()

if(RBK_WITH_SSL)
    find_package(OpenSSL REQUIRED)
endif()

if(RBK_WITH_MINCURL)
    find_package(CURL REQUIRED)
endif()

if(RBK_WITH_MAXMIND)
    pkg_check_modules(MAXMINDDB REQUIRED IMPORTED_TARGET libmaxminddb)
endif()

if(RBK_WITH_ZIPPER)
    pkg_check_modules(LIBZIP REQUIRED IMPORTED_TARGET libzip)
endif()

if(RBK_WITH_QT_NETWORK)
    find_package(Qt6 REQUIRED COMPONENTS Network)
endif()

if(RBK_WITH_REPROC)
    find_package(reproc++ REQUIRED)
endif()

if(RBK_WITH_JEMALLOC)
    pkg_check_modules(JEMALLOC REQUIRED IMPORTED_TARGET jemalloc)
endif()

# ── Core sources (always built) ─────────────────────────────────────────────
set(RBK_SOURCES
    asanOption.cpp
    versioncheck.cpp

    # BoostJson
    BoostJson/depleter.cpp
    BoostJson/extra.cpp
    BoostJson/intrusivedebug.cpp
    BoostJson/isjsonasubset.cpp
    BoostJson/math.cpp
    BoostJson/pretty_print.cpp
    BoostJson/taginvoke.cpp
    BoostJson/to_string.cpp
    BoostJson/util.cpp

    # dateTime
    dateTime/util.cpp

    # filesystem
    filesystem/filefunction.cpp
    filesystem/folder.cpp
    filesystem/suffix.cpp

    # fmtExtra
    fmtExtra/customformatter.cpp

    # gitTrick
    gitTrick/buffer.cpp

    # hash
    hash/crc.cpp
    hash/salt.cpp
    hash/sha.cpp
    hash/string.cpp

    # HTTP
    HTTP/mime.cpp
    HTTP/Payload.cpp
    HTTP/PMFCGI.cpp
    HTTP/url.cpp
    HTTP/util.cpp

    # locale
    locale/codes.cpp
    locale/localev2.cpp

    # log
    log/log.cpp

    # mapExtensor
    mapExtensor/ankerv2.cpp
    mapExtensor/lockguardv2.cpp
    mapExtensor/missingkeyex.cpp
    mapExtensor/rwguard.cpp

    # minMysql
    minMysql/checkschema.cpp
    minMysql/min_mysql.cpp
    minMysql/MITLS.cpp
    minMysql/rowswap.cpp
    minMysql/runnable.cpp
    minMysql/sqlbuffering.cpp
    minMysql/sqlcomposer.cpp
    minMysql/sqlresult.cpp
    minMysql/sqlrowv2.cpp
    minMysql/ttlcache.cpp
    minMysql/utilityfunctions.cpp

    # misc
    misc/b64.cpp
    misc/base32.cpp
    misc/checkoptionalareset.cpp
    misc/csv.cpp
    misc/echo.cpp
    misc/hex.cpp
    misc/QCommandLineParserV2.cpp
    misc/QDebugHandler.cpp
    misc/QElapsedTimerV2.cpp
    misc/runnableV2.cpp
    misc/sleep.cpp
    misc/snowflake.cpp
    misc/sourcelocation.cpp
    misc/typeinfo.cpp

    # mustache
    mustache/extra.cpp
    mustache/renderer.cpp

    # number
    number/doubleoperator.cpp
    number/sanitize.cpp

    # QStacker
    QStacker/exceptionv2.cpp
    QStacker/httpexception.cpp
    QStacker/qstacker.cpp

    # rand
    rand/clampednormaldistribution.cpp
    rand/randutil.cpp
    rand/secureRandom.cpp

    # serialization
    serialization/QDataStreamer.cpp

    # SpaceShipOP
    SpaceShipOP/implementation.cpp

    # string
    string/comparator.cpp
    string/qstring.cpp
    string/qstringview.cpp
    string/stringoso.cpp
    string/util.cpp

    # thread
    thread/shutdown.cpp
    thread/statusProbes.cpp
    thread/threadstatush.cpp
    thread/threadvector.cpp
    thread/tmonitoring.cpp
)

set(RBK_HEADERS
    versioncheck.h

    # BoostJson
    BoostJson/array.h
    BoostJson/depleter.h
    BoostJson/extra.h
    BoostJson/fwd.h
    BoostJson/intrusivedebug.h
    BoostJson/isjsonasubset.h
    BoostJson/JsonRes.h
    BoostJson/math.h
    BoostJson/pretty_print.h
    BoostJson/tagInvokeCrono.h
    BoostJson/taginvoke.h
    BoostJson/to_string.h
    BoostJson/util.h
    BoostJson/override/value_to_108400.hpp
    BoostJson/override/value_to_108500.hpp

    # concept
    concept/concepts.h
    concept/isSharedPtr.h

    # dateTime
    dateTime/qdatetimev2.h
    dateTime/timespecV2.h
    dateTime/util.h

    # defines
    defines/stringDefine.h

    # filesystem
    filesystem/ffCommon.h
    filesystem/filefunction.h
    filesystem/folder.h
    filesystem/suffix.h

    # fmtExtra
    fmtExtra/customformatter.h
    fmtExtra/dynamic.h
    fmtExtra/fromEnum.h
    fmtExtra/includeMe.h

    # gitTrick
    gitTrick/buffer.h

    # hash
    hash/crc.h
    hash/rapidhash.h
    hash/salt.h
    hash/sha.h
    hash/string.h

    # HTTP
    HTTP/mime.h
    HTTP/staticPath.h
    HTTP/PMFCGI.h
    HTTP/url.h
    HTTP/util.h

    # locale
    locale/codes.h
    locale/localev2.h

    # log
    log/log.h

    # magicEnum
    magicEnum/magic_enum.hpp
    magicEnum/magic_from_string.hpp

    # mapExtensor
    mapExtensor/ankerl_unordered_dense.h
    mapExtensor/ankerv2.h
    mapExtensor/fixedSizeVector.h
    mapExtensor/hmap.h
    mapExtensor/indexedvector.h
    mapExtensor/joinVector.h
    mapExtensor/lockguardv2.h
    mapExtensor/mapV2.h
    mapExtensor/missingkeyex.h
    mapExtensor/NotFoundMixin.h
    mapExtensor/OptionalV2.h
    mapExtensor/qmapV2.h
    mapExtensor/RRList.h
    mapExtensor/rwguard.h
    mapExtensor/ThreadSafeMultiIndex.hpp
    mapExtensor/ThreadSafeVector.hpp
    mapExtensor/valueMitWarning.h
    mapExtensor/vectorV2.h

    # minMysql
    minMysql/checkschema.h
    minMysql/checkSchema/CheckSchemaConf.h
    minMysql/checkSchema/CheckSchemaDescribe.h
    minMysql/DBConf.h
    minMysql/min_mysql.h
    minMysql/MITLS.h
    minMysql/mymaria.h
    minMysql/rowswap.h
    minMysql/runnable.h
    minMysql/sqlbuffering.h
    minMysql/sqlcomposer.h
    minMysql/sqlresult.h
    minMysql/sqlRow.h
    minMysql/sqlrowv2.h
    minMysql/sqlrowv2swap.h
    minMysql/ttlcache.h
    minMysql/utilityfunctions.h

    # misc
    misc/b64.h
    misc/base32.h
    misc/checkoptionalareset.h
    misc/controlFlowMacro.h
    misc/csv.h
    misc/decimate.h
    misc/echo.h
    misc/escapeH.h
    misc/hex.h
    misc/safeFilename.h
    misc/intTypes.h
    misc/NanoSpammerConfigDescribe.h
    misc/ParallelForeach.h
    misc/QCommandLineParserV2.h
    misc/QDebugConfig.h
    misc/QDebugHandler.h
    misc/QElapsedTimerV2.h
    misc/runnableV2.h
    misc/sleep.h
    misc/snowflake.h
    misc/sourcelocation.h
    misc/swapType.h
    misc/typeinfo.h

    # mixin
    mixin/CopyAssignable.h
    mixin/NoCopy.h

    # mustache
    mustache/boost/mustache.hpp
    mustache/extra.h

    # number
    number/converter.h
    number/doubleoperator.h
    number/intTypes.h
    number/sanitize.h

    # QStacker
    QStacker/backward.hpp
    QStacker/CxaLevel.h
    QStacker/exceptionv2.h
    QStacker/httpexception.h
    QStacker/qstacker.h

    # RAII
    RAII/resetAfterUse.h

    # rand
    rand/clampednormaldistribution.h
    rand/randutil.h
    rand/secureRandom.h

    # serialization
    serialization/asstring.h
    serialization/QDataStreamer.h
    serialization/serialize.h

    # SpaceShipOP
    SpaceShipOP/qdateship.h
    SpaceShipOP/qstringship.h

    # string
    string/comparator.h
    string/concept.h
    string/qstring.h
    string/qstringview.h
    string/stringoso.h
    string/util.h

    # thread
    thread/shutdown.h
    thread/statusPageConf.h
    thread/statusPageConfDescribe.h
    thread/statusProbes.h
    thread/threadstatush.h
    thread/threadvector.h
    thread/tmonitoring.h

    # types
    types/isOptional.h
)

# ── Optional: Boost.Beast ────────────────────────────────────────────────────
if(RBK_WITH_BOOST_BEAST)
    list(APPEND RBK_SOURCES
        HTTP/authHandler.cpp
        HTTP/authAdv.cpp
        session/sessionStore.cpp
        session/sessionAdmin.cpp
        rateLimit/rateLimit.cpp
        HTTP/loginLimiter.cpp
        HTTP/beast.cpp
        HTTP/beastConfig.cpp
        HTTP/canned_reply.cpp
        HTTP/clientIp.cpp
        HTTP/router.cpp
        HTTP/select2.cpp
    )
    list(APPEND RBK_HEADERS
        HTTP/authHandler.h
        HTTP/authAdv.h
        session/sessionStore.h
        session/sessionAdmin.h
        rateLimit/rateLimit.h
        liveTable/liveTable.h
        HTTP/loginLimiter.h
        HTTP/beast.h
        HTTP/beastConfig.h
        HTTP/canned_reply.h
        HTTP/clientIp.h
        HTTP/Payload.h
        HTTP/router.h
        HTTP/select2.h
    )
endif()

# ── Optional: Boost.MySQL ───────────────────────────────────────────────────
if(RBK_WITH_BOOST_MYSQL)
    list(APPEND RBK_SOURCES BoostMysql/includeme.cpp)
    list(APPEND RBK_HEADERS BoostMysql/includeme.h)
endif()

# ── Optional: jemalloc ──────────────────────────────────────────────────────
if(RBK_WITH_JEMALLOC)
    list(APPEND RBK_SOURCES jemalloc/jemutil.cpp)
    list(APPEND RBK_HEADERS jemalloc/jemutil.h jemalloc/jemalloc.html)
    set_source_files_properties(jemalloc/jemutil.cpp PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/jemalloc/jemalloc.html")
endif()

# ── Optional: libsodium ─────────────────────────────────────────────────────
if(RBK_WITH_SODIUM)
    list(APPEND RBK_SOURCES Sodium/crypto.cpp)
    list(APPEND RBK_HEADERS Sodium/crypto.h)
endif()

# ── Optional: Argon2id + crypt_r password hashing ───────────────────────────
if(RBK_WITH_ARGON2)
    list(APPEND RBK_SOURCES hash/passwordHash.cpp)
    list(APPEND RBK_HEADERS hash/passwordHash.h)
endif()

# ── Optional: OpenSSL + TOTP ────────────────────────────────────────────────
if(RBK_WITH_SSL)
    list(APPEND RBK_SOURCES totp/totp.cpp)
    list(APPEND RBK_HEADERS totp/totp.h)
endif()

# ── Optional: reproc ────────────────────────────────────────────────────────
if(RBK_WITH_REPROC)
    list(APPEND RBK_SOURCES misc/executor.cpp)
    list(APPEND RBK_HEADERS misc/executor.h)
endif()

# ── Optional: libzip ────────────────────────────────────────────────────────
if(RBK_WITH_ZIPPER)
    list(APPEND RBK_SOURCES misc/zip.cpp)
    list(APPEND RBK_HEADERS misc/zip.h)
endif()

# ── Optional: libcurl ───────────────────────────────────────────────────────
if(RBK_WITH_MINCURL)
    list(APPEND RBK_SOURCES
        minCurl/curlpp.cpp
        minCurl/errorlog.cpp
        minCurl/mincurl.cpp
    )
    list(APPEND RBK_HEADERS
        minCurl/curlpp.h
        minCurl/errorlog.h
        minCurl/mincurl.h
        minCurl/qstringtokenizer.h
    )
    if(RBK_WITH_MAILFETCHER)
        list(APPEND RBK_SOURCES minCurl/mailfetcher.cpp)
        list(APPEND RBK_HEADERS minCurl/mailfetcher.h)
    endif()
endif()

# ── Optional: ClickHouse ────────────────────────────────────────────────────
if(RBK_WITH_CLICKHOUSE)
    list(APPEND RBK_SOURCES minMysql/clickhouse.cpp)
    list(APPEND RBK_HEADERS
        minMysql/clickhouse.h
        minMysql/ClickHouseException.h
    )
endif()

# ── Optional: QR code ───────────────────────────────────────────────────────
if(RBK_WITH_QRCODE)
    list(APPEND RBK_SOURCES
        QR/qr_code.cpp
        QR/qrcodegen.cpp
    )
    list(APPEND RBK_HEADERS
        QR/qr_code.h
        QR/qrcodegen.hpp
    )
endif()

# ── Optional: rapidjson (deprecated, use BoostJson/) ───────────────────────
if(RBK_WITH_RAPIDJSON)
    list(APPEND RBK_SOURCES
        JSON/jsonreader.cpp
        JSON/safeGet.cpp
        JSON/various.cpp
        rapidjson/rapidAssert.cpp
    )
    list(APPEND RBK_HEADERS
        JSON/JSONReaderConst.h
        JSON/jsonreader.h
        JSON/safeGet.h
        JSON/various.h
        rapidjson/includeMe.h
    )
endif()

# ── Optional: APCU caching ──────────────────────────────────────────────────
if(RBK_WITH_APCU)
    list(APPEND RBK_SOURCES
        caching/apcu2.cpp
        caching/apcuTest.cpp
        caching/cachable.cpp
    )
    list(APPEND RBK_HEADERS
        caching/apcu2.h
        caching/cachable.h
    )
endif()

# ── Optional: Qt Network extras ─────────────────────────────────────────────
if(RBK_WITH_QT_NETWORK)
    list(APPEND RBK_SOURCES qhostaddress.cpp)
    list(APPEND RBK_HEADERS qhostaddress.h)
endif()

# ── Git version embedding ───────────────────────────────────────────────────
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/gitTrick/submoduleInfo")
    # use existing file
else()
    file(TOUCH "${CMAKE_CURRENT_SOURCE_DIR}/gitTrick/submoduleInfo")
endif()

# Qt resource for submodule info
qt6_add_resources(RBK_QRC gitTrick/resources.qrc)
list(APPEND RBK_SOURCES ${RBK_QRC})

# Ninja / Make start TUs in add_library() order. beast.cpp is the Beast
# listener (~14MB .o); leaving it last means -jN idles on it.
set(_rbk_compile_first
    HTTP/beast.cpp
    BoostJson/extra.cpp
    minMysql/min_mysql.cpp
    minMysql/checkschema.cpp
    HTTP/router.cpp
    HTTP/PMFCGI.cpp
    caching/apcu2.cpp
    filesystem/filefunction.cpp
    minMysql/utilityfunctions.cpp
)
set(_rbk_front)
foreach(_src IN LISTS _rbk_compile_first)
    if(_src IN_LIST RBK_SOURCES)
        list(APPEND _rbk_front "${_src}")
        list(REMOVE_ITEM RBK_SOURCES "${_src}")
    endif()
endforeach()
list(PREPEND RBK_SOURCES ${_rbk_front})
unset(_rbk_compile_first)
unset(_rbk_front)
unset(_src)

# ── Library target ──────────────────────────────────────────────────────────
add_library(rbk STATIC ${RBK_SOURCES} ${RBK_HEADERS})
add_library(rbk::rbk ALIAS rbk)

# ── C++26 with GNU extensions (propagates to dependents via PUBLIC feature requirement)
set_target_properties(rbk PROPERTIES CXX_EXTENSIONS ON)
target_compile_features(rbk PUBLIC cxx_std_26)

# ── Compiler warnings & hardening (private -- don't leak to consumers) ──────
target_compile_options(rbk PRIVATE
    -Wall -Wextra -Wpedantic
    -Wshadow -Wconversion
    -Wunused -Wunused-function
    -fno-permissive
    -Werror=return-type
    -fvisibility=hidden
    -ftrivial-auto-var-init=pattern
    # GCC 14+ only; clang (used for the libFuzzer tree) rejects it as an unknown argument.
    $<$<CXX_COMPILER_ID:GNU>:-fdiagnostics-all-candidates>
)

# ── Include directories ─────────────────────────────────────────────────────
target_include_directories(rbk
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/..>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
        $<INSTALL_INTERFACE:$<INSTALL_PREFIX>/include;$<INSTALL_PREFIX>/include/rbk>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/mustache
)
if(RBK_WITH_RAPIDJSON)
    target_include_directories(rbk PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/rapidjson)
endif()

# Treat Qt headers as system headers to suppress warnings
get_target_property(_qt_inc Qt6::Core INTERFACE_INCLUDE_DIRECTORIES)
if(_qt_inc)
    target_include_directories(rbk SYSTEM PRIVATE ${_qt_inc})
endif()

# ── Compile definitions ─────────────────────────────────────────────────────
target_compile_definitions(rbk
    PUBLIC
        QT_DEPRECATED_WARNINGS
        # file:line in QMessageLogContext also in release builds: the warning mail cooldown keys on it
        QT_MESSAGELOGCONTEXT
    PRIVATE
        BuildDir="${CMAKE_BINARY_DIR}"
        BasePath="${CMAKE_SOURCE_DIR}"
)

# ── Git describe (buffer.cpp only — do not put GIT_STATUS on the rbk target) ─
# A target-wide -DGIT_STATUS=... lives in flags.make, so any cmake reconfigure
# rebuilds every rbk TU. Keep the hash in a generated header that only
# gitTrick/buffer.cpp includes / depends on.
set(RBK_GIT_STATUS_HEADER "${CMAKE_CURRENT_BINARY_DIR}/git_status_generated.h")
execute_process(
    COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
        -DOUTPUT=${RBK_GIT_STATUS_HEADER}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/write_git_status.cmake"
)
set_source_files_properties(gitTrick/buffer.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}"
    OBJECT_DEPENDS "${RBK_GIT_STATUS_HEADER}"
)

if(UNIX AND RBK_WITH_GIT_TRICK)
    add_custom_command(
        TARGET rbk PRE_BUILD
        COMMAND ${CMAKE_COMMAND}
            -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
            -DOUTPUT=${RBK_GIT_STATUS_HEADER}
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/write_git_status.cmake"
        COMMAND git -C "${CMAKE_SOURCE_DIR}" submodule foreach
                git describe --always --abbrev=99 --dirty
                > "${CMAKE_SOURCE_DIR}/rbk/gitTrick/submoduleInfo"
        COMMENT "Refreshing git info"
    )
endif()

# ── Embed source/build dirs (GCC --embed-dir) ───────────────────────────────
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(rbk PRIVATE
        --embed-dir=${CMAKE_BINARY_DIR}
        --embed-dir=${CMAKE_SOURCE_DIR}
    )
endif()

# ── Core link dependencies ──────────────────────────────────────────────────
target_link_libraries(rbk
    PUBLIC
        Qt6::Core
        Boost::boost
        Boost::charconv # Boost.JSON 1.93 calls it
        fmt::fmt
        PkgConfig::MARIADB
)

if(UNIX AND NOT APPLE)
    target_link_libraries(rbk PUBLIC dw dl)
endif()

if(WIN32)
    # bcrypt: secureRandom. ws2_32 + mswsock: Boost.Asio (MinGW has no auto-link)
    target_link_libraries(rbk PUBLIC dbghelp bcrypt ws2_32 mswsock)
endif()

# ── Optional link dependencies ──────────────────────────────────────────────
if(RBK_WITH_BOOST_BEAST)
    # Beast is header-only but needs Asio / system
endif()

if(RBK_WITH_BOOST_MYSQL)
    target_compile_definitions(rbk PUBLIC BOOST_MYSQL_SEPARATE_COMPILATION)
endif()

if(RBK_WITH_JEMALLOC)
    target_compile_definitions(rbk PUBLIC WITH_Jemalloc)
    # Shared jemalloc interposes malloc as long as -ljemalloc is on the
    # final link line (libc is implicit and comes last). Do not wrap
    # PkgConfig::JEMALLOC in $<LINK_GROUP:RESCAN,...>: it is an INTERFACE
    # imported target and CMake will not apply RESCAN to those (dev warning
    # on every consumer add_executable).
    target_link_libraries(rbk PUBLIC PkgConfig::JEMALLOC)
endif()

if(RBK_WITH_SODIUM)
    target_link_libraries(rbk PUBLIC PkgConfig::SODIUM)
endif()

if(RBK_WITH_ARGON2)
    target_link_libraries(rbk PUBLIC PkgConfig::ARGON2 PkgConfig::LIBCRYPT)
endif()

if(RBK_WITH_SSL)
    target_link_libraries(rbk PUBLIC OpenSSL::SSL OpenSSL::Crypto)
endif()

if(RBK_WITH_REPROC)
    target_compile_definitions(rbk PUBLIC WITH_REPROC)
    target_link_libraries(rbk PUBLIC reproc++)
endif()

if(RBK_WITH_ZIPPER)
    target_link_libraries(rbk PUBLIC PkgConfig::LIBZIP)
endif()

if(RBK_WITH_MAXMIND)
    add_library(rbk_geolite2pp STATIC IMPORTED GLOBAL)
    set_target_properties(rbk_geolite2pp PROPERTIES
        IMPORTED_LOCATION "${CMAKE_CURRENT_SOURCE_DIR}/GeoLite2PP/libgeolite2++.a"
    )
    target_link_libraries(rbk PUBLIC PkgConfig::MAXMINDDB rbk_geolite2pp)
    target_include_directories(rbk PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/GeoLite2PP>
        $<INSTALL_INTERFACE:$<INSTALL_PREFIX>/include/rbk/GeoLite2PP>
    )
endif()

if(RBK_WITH_MINCURL)
    target_compile_definitions(rbk PUBLIC useMinCurl)
    target_link_libraries(rbk PUBLIC CURL::libcurl)
endif()

if(RBK_WITH_QT_NETWORK)
    target_link_libraries(rbk PUBLIC Qt6::Network)
endif()

# ── AddressSanitizer ────────────────────────────────────────────────────────
if(RBK_WITH_ASAN)
    target_compile_options(rbk PUBLIC -fsanitize=address -fno-omit-frame-pointer)
    target_link_options(rbk PUBLIC -fsanitize=address -fno-omit-frame-pointer)
endif()

# ── Unit tests (Boost.Test) ─────────────────────────────────────────────────
if(RBK_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
    # Beast needs APCU (its status route) to link.
    if(RBK_WITH_BOOST_BEAST AND RBK_WITH_APCU)
        add_subdirectory(demo/shutdown)
    endif()
endif()

# ── Install & package config (prebuilt library mode) ─────────────────────────
include(CMakePackageConfigHelpers)

set(_rbk_cfg_deps "")
if(RBK_WITH_QT_NETWORK)
    string(APPEND _rbk_cfg_deps "find_dependency(Qt6 REQUIRED COMPONENTS Network)\n")
endif()
if(RBK_WITH_SODIUM)
    string(APPEND _rbk_cfg_deps "pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)\n")
endif()
if(RBK_WITH_ARGON2)
    string(APPEND _rbk_cfg_deps "pkg_check_modules(ARGON2 REQUIRED IMPORTED_TARGET libargon2)\n")
    string(APPEND _rbk_cfg_deps "pkg_check_modules(LIBCRYPT REQUIRED IMPORTED_TARGET libcrypt)\n")
endif()
if(RBK_WITH_SSL)
    string(APPEND _rbk_cfg_deps "find_dependency(OpenSSL REQUIRED)\n")
endif()
if(RBK_WITH_MINCURL)
    string(APPEND _rbk_cfg_deps "find_dependency(CURL REQUIRED)\n")
endif()
if(RBK_WITH_MAXMIND)
    string(APPEND _rbk_cfg_deps "pkg_check_modules(MAXMINDDB REQUIRED IMPORTED_TARGET libmaxminddb)\n")
endif()
if(RBK_WITH_ZIPPER)
    string(APPEND _rbk_cfg_deps "pkg_check_modules(LIBZIP REQUIRED IMPORTED_TARGET libzip)\n")
endif()
if(RBK_WITH_JEMALLOC)
    string(APPEND _rbk_cfg_deps "pkg_check_modules(JEMALLOC REQUIRED IMPORTED_TARGET jemalloc)\n")
endif()
if(RBK_WITH_REPROC)
    string(APPEND _rbk_cfg_deps "find_dependency(reproc++ REQUIRED)\n")
endif()
if(UNIX AND NOT APPLE)
    string(APPEND _rbk_cfg_deps "find_library(RBK_DW_LIBRARY dw REQUIRED)\n")
    string(APPEND _rbk_cfg_deps "find_library(RBK_DL_LIBRARY dl REQUIRED)\n")
endif()

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/rbkConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/rbkConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/rbk
)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/rbkConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(
    TARGETS rbk
    EXPORT rbkTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

if(RBK_WITH_MAXMIND)
    install(
        FILES GeoLite2PP/libgeolite2++.a
        DESTINATION ${CMAKE_INSTALL_LIBDIR}
    )
endif()

# Headers: explicit glob (avoid install(DIRECTORY) pulling in build/.install trees)
file(GLOB_RECURSE _rbk_install_hdrs
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
)
foreach(_hdr IN LISTS _rbk_install_hdrs)
    if(_hdr MATCHES "^\\.git/" OR _hdr MATCHES "^build" OR _hdr MATCHES "^\\.install/"
        OR _hdr MATCHES "/test/" OR _hdr MATCHES "^test/" OR _hdr MATCHES "/intrusiveTest/"
        OR _hdr MATCHES "^\\.cursor/" OR _hdr MATCHES "^\\.vscode/")
        continue()
    endif()
    get_filename_component(_hdr_dir "${_hdr}" DIRECTORY)
    if(_hdr_dir STREQUAL "." OR _hdr_dir STREQUAL "")
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/${_hdr}"
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/rbk)
    else()
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/${_hdr}"
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/rbk/${_hdr_dir})
    endif()
endforeach()

install(
    EXPORT rbkTargets
    FILE rbkTargets.cmake
    NAMESPACE rbk::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/rbk
)

install(
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/rbkConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/rbkConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/rbk
)
