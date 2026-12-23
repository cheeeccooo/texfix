cmake_minimum_required(VERSION 3.21)
project(Texfix VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
# Programma, prove e misure vanno in build/Release e build/Debug, qualunque sia la cartella di lavoro di CMake (quelle di
# build.sh e build.cmd sono build/cmake/Release e build/cmake/Debug).
set(TEXFIX_OUTPUT_DIR "${CMAKE_SOURCE_DIR}/build/$<CONFIG>")
if(MSVC)
    # i sorgenti sono in UTF-8 (testi in italiano, «», ·); __cplusplus vero; niente min/max di windows.h
    add_compile_options(/utf-8 /Zc:__cplusplus /permissive- /bigobj)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Concurrent Qml Quick QuickControls2 Pdf Test)
qt_standard_project_setup(REQUIRES 6.8)

# Il motore: nessuna finestra. Lo usano il programma e le prove, chiamandolo direttamente.
qt_add_library(texfix_core STATIC
    src/core/Files.cpp
    src/core/Tools.cpp
    src/core/Install.cpp
    src/core/Snippets.cpp
    src/core/Project.cpp
    src/core/TexLog.cpp
    src/core/Compiler.cpp
    src/core/SyncTex.cpp
    src/core/History.cpp
    src/core/Settings.cpp
    src/core/Rules.cpp
    src/core/Style.cpp
    src/core/StyleSwitch.cpp
    src/core/Model.cpp
    src/core/Words.cpp
    src/core/Job.cpp
    src/core/Usage.cpp
    src/core/Pages.cpp
    src/core/Blocks.cpp
    src/core/Prompts.cpp
    src/core/Convert.cpp
    src/core/Review.cpp
    src/core/Figures.cpp
    src/core/Fix.cpp
    src/core/Layout.cpp
    src/core/AgentTools.cpp
    src/core/Worker.cpp
    src/core/Run.cpp
    src/core/Plans.cpp
    src/core/NewLesson.cpp
    src/core/Sort.cpp
    src/core/Concepts.cpp
    src/core/Git.cpp
    src/core/Course.cpp
    src/core/TexSource.cpp
    src/core/Profiles.cpp
    src/core/Provenance.cpp
    src/core/Sources.cpp
)
# Le regole editoriali predefinite entrano nel motore come :/regole/…
file(GLOB_RECURSE RULE_FILES CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} regole/*.md profili/*.md stili/*.json stili/*.sty)
qt_add_resources(texfix_core "regole" PREFIX "/" FILES ${RULE_FILES})
# la parte TeX dei disegni già composti, per le compilazioni di misura di una lezione (Compiler::compileSync)
qt_add_resources(texfix_core "disegni" PREFIX "/" BASE src/core FILES src/core/drawings.tex)
target_include_directories(texfix_core PUBLIC src)
target_link_libraries(texfix_core PUBLIC Qt6::Core Qt6::Gui Qt6::Pdf)

# SyncTeX letto dentro il motore (licenza MIT), la stessa libreria del programma `synctex` a versione fissa: le risposte
# sono quelle di `synctex view`, ma senza un processo per domanda (l'impaginazione ne fa migliaia). Vuole zlib: quella
# del sistema, o scaricata dove non c'è (Windows).
include(FetchContent)
FetchContent_Declare(synctex
    URL https://github.com/jlaurens/synctex/archive/c3641da45b41cd61f9e625fe722d0a8d54cedaa9.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR no-cmake-here)
FetchContent_MakeAvailable(synctex)
find_package(ZLIB QUIET)
if(NOT ZLIB_FOUND)
    set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(zlib
        URL https://github.com/madler/zlib/archive/refs/tags/v1.3.1.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(zlib)
    target_include_directories(zlibstatic SYSTEM PUBLIC ${zlib_SOURCE_DIR} ${zlib_BINARY_DIR})
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
endif()
add_library(synctexparser STATIC ${synctex_SOURCE_DIR}/synctex_parser.c ${synctex_SOURCE_DIR}/synctex_parser_utils.c)
set_target_properties(synctexparser PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_include_directories(synctexparser SYSTEM PUBLIC ${synctex_SOURCE_DIR})
target_link_libraries(synctexparser PUBLIC ZLIB::ZLIB)
if(WIN32)
    target_link_libraries(synctexparser PUBLIC shlwapi)   # PathFindExtensionA, PathFindFileNameA
endif()
if(MSVC)
    target_compile_options(synctexparser PRIVATE /w /FI${CMAKE_SOURCE_DIR}/cmake/synctex_msvc.h)
else()
    target_compile_options(synctexparser PRIVATE -w)
endif()
target_link_libraries(texfix_core PRIVATE synctexparser)

option(TEXFIX_APP "Compila anche il programma, non solo il motore e le prove" ON)
if(TEXFIX_APP)
# Lo stile dei controlli: menu e suggerimenti come il resto di Texfix (colori e misure da Theme); il resto da Basic.
set(STYLE_FILES qml/style/ToolTip.qml qml/style/Menu.qml qml/style/MenuItem.qml qml/style/MenuSeparator.qml)
foreach(f ${STYLE_FILES})
    get_filename_component(n ${f} NAME)
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${n})
endforeach()
qt_add_library(texfix_style STATIC)
qt_add_qml_module(texfix_style
    URI TexfixStyle
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/TexfixStyle
    QML_FILES ${STYLE_FILES}
    IMPORTS QtQuick.Controls.Basic
)
target_link_libraries(texfix_style PRIVATE Qt6::Quick Qt6::QuickControls2)

# Le formule disegnate nel programma, come in Studify: MicroTeX (licenza MIT; i suoi font Computer Modern hanno le loro
# licenze in res/fonts) e tinyxml2 (zlib), a versione fissa. Se ne compila solo il nucleo: il disegno con QPainter è in
# src/app/Formulas.cpp. Le risorse (font e tabelle) vanno accanto al programma.
include(FetchContent)
FetchContent_Declare(microtex
    URL https://github.com/NanoMichael/MicroTeX/archive/0e3707f6dafebb121d98b53c64364d16fefe481d.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR no-cmake-here) # il suo CMakeLists vuole tinyxml2 da pkg-config e compila gli esempi
set(tinyxml2_BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(tinyxml2
    URL https://github.com/leethomason/tinyxml2/archive/refs/tags/10.0.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(microtex tinyxml2)
file(GLOB_RECURSE _microtex_sources CONFIGURE_DEPENDS
    ${microtex_SOURCE_DIR}/src/atom/*.cpp ${microtex_SOURCE_DIR}/src/box/*.cpp ${microtex_SOURCE_DIR}/src/core/*.cpp
    ${microtex_SOURCE_DIR}/src/fonts/*.cpp ${microtex_SOURCE_DIR}/src/utils/*.cpp ${microtex_SOURCE_DIR}/src/res/*.cpp)
add_library(microtex STATIC ${_microtex_sources} ${microtex_SOURCE_DIR}/src/latex.cpp ${microtex_SOURCE_DIR}/src/render.cpp)
set_target_properties(microtex PROPERTIES CXX_STANDARD 17 AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_include_directories(microtex SYSTEM PUBLIC ${microtex_SOURCE_DIR}/src)
target_link_libraries(microtex PRIVATE tinyxml2)
if(MSVC)
    target_compile_options(microtex PRIVATE /w)
else()
    target_compile_options(microtex PRIVATE -w)
endif()

# Il programma: una finestra sola in Qt Quick; i tipi C++ di src/app sono il suo modello.
qt_add_executable(texfix MACOSX_BUNDLE
    src/app/main.cpp
)
qt_add_qml_module(texfix
    URI Texfix
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Texfix
    QML_FILES
        qml/Main.qml
        qml/SetupWindow.qml
        qml/Welcome.qml
        qml/ProjectView.qml
        qml/ProjectPanel.qml
        qml/EditorPane.qml
        qml/TexEditor.qml
        qml/ImageView.qml
        qml/PdfPane.qml
        qml/BottomPanel.qml
        qml/StatusBar.qml
        qml/TxButton.qml
        qml/TxScroll.qml
        qml/TxLabel.qml
        qml/TxSheet.qml
        qml/TxSegmented.qml
        qml/TxTextArea.qml
        qml/TxRendered.qml
        qml/TxChoice.qml
        qml/TxReloader.qml
        qml/ReviewDeck.qml
        qml/SettingsSheet.qml
        qml/PreferencesSheet.qml
        qml/StyleRolesSheet.qml
        qml/StyleMatchSheet.qml
        qml/ReviewView.qml
        qml/FiguresView.qml
        qml/LayoutView.qml
        qml/RunView.qml
        qml/UsageControls.qml
        qml/ProfileView.qml
        qml/SourcesView.qml
        qml/ChatPane.qml
        qml/PlanView.qml
        qml/ConceptPlan.qml
        qml/GitPanel.qml
        qml/DiffView.qml
        qml/RenameSheet.qml
        qml/ProfileSheet.qml
        qml/MarkdownView.qml
    SOURCES
        src/app/Theme.h src/app/Theme.cpp
        src/app/Setup.h src/app/Setup.cpp
        src/app/Workspace.h src/app/Workspace.cpp src/app/WorkspaceRun.cpp src/app/RunWindow.h src/app/RunWindow.cpp src/app/WorkspaceReview.cpp
        src/app/EditorBackend.h src/app/EditorBackend.cpp
        src/app/LatexHighlighter.h src/app/LatexHighlighter.cpp
        src/app/LineGutter.h src/app/LineGutter.cpp
        src/app/PdfBackend.h src/app/PdfBackend.cpp
        src/app/Chat.h src/app/Chat.cpp
        src/app/Formulas.h src/app/Formulas.cpp
        src/app/LatexText.h src/app/LatexText.cpp
)
target_include_directories(texfix PRIVATE src src/app)
target_compile_definitions(texfix PRIVATE TEXFIX_VERSION="${PROJECT_VERSION}")
# L'icona (tools/icona.py la disegna): nella finestra, nel programma di Windows, nel pacchetto del Mac
qt_add_resources(texfix "icone" PREFIX "/" FILES icone/texfix.png installer/programmi.sh)
if(WIN32)
    target_sources(texfix PRIVATE icone/texfix.rc)
elseif(APPLE)
    target_sources(texfix PRIVATE icone/texfix.icns)
    set_source_files_properties(icone/texfix.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
target_link_libraries(texfix PRIVATE texfix_core texfix_styleplugin Qt6::Test Qt6::Network Qt6::Concurrent Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Pdf microtex)
# le risorse di MicroTeX: nel pacchetto sul Mac (Contents/Resources/microtex), accanto al programma altrove; se mancano,
# quelle scaricate
target_compile_definitions(texfix PRIVATE TEXFIX_MICROTEX_RES="${microtex_SOURCE_DIR}/res")
if(APPLE)
    add_custom_command(TARGET texfix POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${microtex_SOURCE_DIR}/res $<TARGET_BUNDLE_CONTENT_DIR:texfix>/Resources/microtex)
else()
    add_custom_command(TARGET texfix POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${microtex_SOURCE_DIR}/res $<TARGET_FILE_DIR:texfix>/microtex)
endif()
set_target_properties(texfix PROPERTIES
    OUTPUT_NAME "Texfix"
    RUNTIME_OUTPUT_DIRECTORY "${TEXFIX_OUTPUT_DIR}"
    MACOSX_BUNDLE_BUNDLE_NAME "Texfix"
    MACOSX_BUNDLE_GUI_IDENTIFIER "it.checco.texfix.nuovo"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_ICON_FILE texfix.icns
)
# Su Windows le librerie di Qt vanno accanto al programma: così si apre con un doppio clic, e prove e misure (nella stessa
# cartella) le trovano. qoffscreen serve alle prove senza schermo.
if(WIN32)
    add_custom_command(TARGET texfix POST_BUILD COMMAND $<TARGET_FILE:Qt6::windeployqt> $<IF:$<CONFIG:Debug>,--debug,--release>
        --qmldir ${CMAKE_SOURCE_DIR}/qml --no-translations --no-compiler-runtime --include-plugins qoffscreen --verbose 0
        $<TARGET_FILE:texfix>)
else()
    # Il pacchetto che va in giro da solo, con le librerie di Qt: «cmake --install», per installer/pacchetto.sh
    include(GNUInstallDirs)
    install(TARGETS texfix COMPONENT pacchetto BUNDLE DESTINATION . RUNTIME DESTINATION bin)
    if(NOT APPLE)
        set_target_properties(texfix PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
        install(DIRECTORY ${microtex_SOURCE_DIR}/res/ DESTINATION bin/microtex COMPONENT pacchetto)
        install(FILES icone/texfix.png DESTINATION share COMPONENT pacchetto)
    endif()
    qt_generate_deploy_qml_app_script(TARGET texfix OUTPUT_SCRIPT deploy_script NO_UNSUPPORTED_PLATFORM_ERROR)
    install(SCRIPT ${deploy_script} COMPONENT pacchetto)
endif()
endif()

# Le prove del motore: senza finestre e senza modello.
enable_testing()
qt_add_executable(texfix_tests tests/tst_core.cpp)
target_link_libraries(texfix_tests PRIVATE texfix_core Qt6::Test)
target_compile_definitions(texfix_tests PRIVATE TEXFIX_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME core COMMAND texfix_tests)

# Le misure: i tempi di ciò che l'interfaccia rifà spesso, confrontati con quelli di riferimento (tests/misure.txt).
qt_add_executable(texfix_bench tests/bench.cpp)
target_link_libraries(texfix_bench PRIVATE texfix_core)
target_compile_definitions(texfix_bench PRIVATE TEXFIX_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
# su Windows qt_add_executable fa un programma a finestre, senza console: prove e misure scrivono sulla console
set_target_properties(texfix_tests texfix_bench PROPERTIES WIN32_EXECUTABLE FALSE RUNTIME_OUTPUT_DIRECTORY "${TEXFIX_OUTPUT_DIR}")
