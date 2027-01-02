cmake_minimum_required(VERSION 3.22)
project(Trait64 VERSION 1.20.0 LANGUAGES C CXX)
set(T64_DEFAULT_VERSION "${PROJECT_VERSION}-dev.1")
# Flathub et le Snap Store bâtissent une étiquette sans passer de version : la dernière
# entrée des notes AppStream fait foi, pour ne pas la recopier dans chaque recette.
option(T64_VERSION_FROM_METAINFO "Read the version from the AppStream metainfo" OFF)
if(T64_VERSION_FROM_METAINFO)
  file(STRINGS packaging/flatpak/io.github.simzygit.Trait64.metainfo.xml t64_release REGEX "<release version=" LIMIT_COUNT 1)
  string(REGEX REPLACE ".*version=\"([^\"]+)\".*" "\\1" t64_release "${t64_release}")
  string(REPLACE "~" "-" T64_DEFAULT_VERSION "${t64_release}")
endif()
# Le numéro par défaut n'est pas gardé en cache : un dossier déjà configuré annoncerait
# l'ancien après un « git pull », et le logiciel proposerait sans fin la même mise à jour.
set(T64_RELEASE_VERSION "" CACHE STRING "Published semantic version")
if(NOT T64_RELEASE_VERSION OR T64_RELEASE_VERSION MATCHES "-dev\\.1$")
  set(T64_RELEASE_VERSION "${T64_DEFAULT_VERSION}")
endif()
add_compile_definitions(T64_VERSION="${T64_RELEASE_VERSION}")
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(T64_BUILD_GUI "Build the Qt desktop application" ON)
option(T64_SANITIZERS "Enable address and undefined behavior sanitizers" OFF)
option(T64_FUZZING "Build the libFuzzer target for everything Trait64 reads (Clang only)" OFF)
option(T64_BENCHMARKS "Build opt-in database and real-PGN benchmarks" OFF)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra -Wpedantic -Wformat=2)
  # -Wshadow ne fait partie ni de -Wall ni de -Wextra, et c'est pourtant lui qui aurait
  # évité qu'une variable de boucle masque un drapeau dans la recherche d'ouvertures :
  # le test lisait alors un pointeur toujours non nul. MSVC le signalait déjà (C4456).
  # Réservé au code du logiciel : dans les tests, réutiliser un nom dans une portée
  # imbriquée est courant et sans danger, et seize avertissements noieraient le signal.
  set(T64_SHADOW_WARNING -Wshadow)
endif()
if(MSVC)
  # Sources are UTF-8 (accents, figurines); /Zc:__cplusplus reports the real standard.
  # TweetNaCl est du C : les options propres au C++ ne le concernent pas.
  add_compile_options(/utf-8 /W4 "$<$<COMPILE_LANGUAGE:CXX>:/permissive-;/Zc:__cplusplus;/EHsc>")
  add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()
if(T64_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
if(T64_FUZZING)
  add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
# Les protections que chaque distribution pose, ou pas, sur ce qu'elle compile : le paquet
# publié sort de Debian 12, qui n'en pose aucune de lui-même.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
include(CheckPIESupported)
check_pie_supported()
if(MSVC)
  add_compile_options(/guard:cf)
  add_link_options(/guard:cf)
elseif(NOT T64_SANITIZERS AND NOT T64_FUZZING)
  add_compile_options(-fstack-protector-strong "$<$<CONFIG:Release,RelWithDebInfo>:-U_FORTIFY_SOURCE;-D_FORTIFY_SOURCE=2>")
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_compile_options(-fstack-clash-protection)
    add_link_options(-Wl,-z,relro,-z,now,-z,noexecstack)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
      add_compile_options(-fcf-protection)
    endif()
  endif()
endif()
find_package(Threads REQUIRED)
add_library(t64core libs/core/game.cpp libs/core/drills.cpp libs/core/formats.cpp libs/core/parallel.cpp libs/core/explanation.cpp libs/core/html_export.cpp libs/core/training.cpp libs/core/structure.cpp libs/core/tactics.cpp libs/core/matepatterns.cpp libs/core/polyglot.cpp libs/core/ctg.cpp libs/core/treebooks.cpp libs/core/eboard.cpp libs/core/accuracy.cpp libs/core/findings.cpp libs/core/book.cpp libs/core/hardware.cpp libs/core/moveorder.cpp libs/core/qr.cpp libs/core/themes.cpp libs/core/cql.cpp libs/core/fsrs.cpp libs/core/styles.cpp libs/core/endings.cpp libs/core/voice.cpp libs/core/gif.cpp libs/core/video.cpp libs/core/league.cpp libs/core/pairing.cpp libs/core/rating.cpp libs/core/peers.cpp libs/core/composition.cpp libs/core/formations.cpp libs/core/terrains.cpp libs/core/scoresheet.cpp libs/core/variant.cpp libs/core/style.cpp libs/core/anki.cpp)
# Nayuki's QR Code generator (MIT), for the links a phone reads off the screen.
add_library(qrcodegen STATIC third_party/qrcodegen/qrcodegen.cpp)
target_include_directories(qrcodegen SYSTEM PUBLIC third_party/qrcodegen)
set_target_properties(qrcodegen PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(t64core PUBLIC Threads::Threads)
target_link_libraries(t64core PRIVATE qrcodegen)
target_compile_options(t64core PRIVATE ${T64_SHADOW_WARNING})
target_include_directories(t64core PUBLIC libs/core)
target_include_directories(t64core SYSTEM PUBLIC third_party/chess-library)
include(CTest)
if(BUILD_TESTING)
  add_executable(core_tests tests/core_tests.cpp)
  target_link_libraries(core_tests PRIVATE t64core)
  target_compile_definitions(core_tests PRIVATE T64_SOURCE="${CMAKE_SOURCE_DIR}")
  add_test(NAME core COMMAND core_tests)
  add_executable(robustness_tests tests/robustness_tests.cpp)
  target_link_libraries(robustness_tests PRIVATE t64core)
  add_test(NAME robustness COMMAND robustness_tests)
  if(T64_SANITIZERS)
    # The full mutation corpus is CPU-heavy in unoptimized ASan/UBSan builds.
    set_tests_properties(robustness PROPERTIES TIMEOUT 300)
  else()
    set_tests_properties(robustness PROPERTIES TIMEOUT 120)
  endif()
endif()
if(T64_BUILD_GUI)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Sql Concurrent Test Network)
  find_package(LibArchive REQUIRED)
  find_package(SQLite3 REQUIRED)
  set(CMAKE_AUTOMOC ON)
  add_library(t64storage libs/database/analyses.cpp libs/database/repertoires.cpp libs/database/repertoirescan.cpp libs/database/repertoireplan.cpp libs/database/repertoireexam.cpp libs/database/imports.cpp libs/database/incoming.cpp libs/database/facts.cpp libs/database/sources.cpp libs/database/database.cpp libs/database/insights.cpp libs/database/scaling.cpp libs/database/archive.cpp libs/database/positions.cpp libs/database/lightindex.cpp libs/database/puzzles.cpp libs/database/croissant.cpp libs/database/scid.cpp libs/database/scidwrite.cpp libs/database/chessbasewrite.cpp libs/database/chessbase.cpp libs/database/chessbase2.cpp libs/database/cbv.cpp libs/database/cbz.cpp libs/database/plans.cpp libs/database/routes.cpp libs/database/speeds.cpp libs/database/crosstable.cpp libs/database/names.cpp libs/database/duels.cpp libs/database/notebooks.cpp libs/database/terrains.cpp libs/database/endings.cpp libs/database/briefs.cpp libs/database/mistakes.cpp libs/database/repair.cpp libs/database/opponent.cpp libs/database/forecast.cpp libs/database/stats.cpp
  libs/database/slices.cpp libs/database/countries.cpp libs/database/exercises.cpp libs/database/course.cpp libs/database/housekeeping.cpp)
  target_link_libraries(t64storage PUBLIC t64core Qt6::Core Qt6::Sql PRIVATE SQLite::SQLite3)
  target_compile_options(t64storage PRIVATE ${T64_SHADOW_WARNING})
  target_include_directories(t64storage PUBLIC libs/database)
  if(T64_BENCHMARKS)
    add_executable(database_benchmark tests/database_benchmark.cpp)
    target_link_libraries(database_benchmark PRIVATE t64storage)
    add_executable(pgn_benchmark tests/pgn_benchmark.cpp)
    target_link_libraries(pgn_benchmark PRIVATE t64storage)
    add_executable(search_probe tests/search_probe.cpp)
    target_link_libraries(search_probe PRIVATE t64storage)
    if(BUILD_TESTING)
      find_package(Python3 REQUIRED COMPONENTS Interpreter)
      add_test(NAME pgn_benchmark_safety COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_pgn_benchmark.py $<TARGET_FILE:pgn_benchmark>)
      set_tests_properties(pgn_benchmark_safety PROPERTIES TIMEOUT 60)
      # Une seconde à peine, à la plus petite échelle acceptée : c'est l'absence de ce
      # test qui a laissé le banc de base planter pendant toute une migration de schéma.
      add_test(NAME database_benchmark_safety COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_database_benchmark.py $<TARGET_FILE:database_benchmark>)
      set_tests_properties(database_benchmark_safety PROPERTIES TIMEOUT 300)
      # Des temps ne se comparent qu'entre programmes optimisés de la même façon.
      if(CMAKE_BUILD_TYPE STREQUAL "Release")
        add_test(NAME speed COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_speed.py $<TARGET_FILE:database_benchmark>)
        set_tests_properties(speed PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
      endif()
    endif()
  endif()
  # Sans rien compiler de plus : dès que Python est là, ces contrôles passent partout.
  if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
      # Une phrase sans traduction retombe sur le français : l'interface anglaise se met
      # à parler français par endroits, et cela ne se voit qu'à l'usage.
      add_test(NAME translations COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_translations.py)
      add_test(NAME interface_layouts COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_layouts.py)
      add_test(NAME interface_names COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_names.py)
      set_tests_properties(translations PROPERTIES TIMEOUT 60)
      if(UNIX AND NOT APPLE)
        # Le --uninstall du script ne retirait que l'AppImage : qui avait posé le paquet
        # Debian s'entendait répondre « désinstallé » avec le logiciel toujours en place.
        add_test(NAME uninstall COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_uninstall.py)
        set_tests_properties(uninstall PROPERTIES TIMEOUT 120)
      endif()
    endif()
  endif()
  add_library(t64engine libs/engine/uci.cpp libs/engine/comparison.cpp libs/engine/tournament.cpp libs/engine/playouts.cpp libs/engine/deepening.cpp libs/engine/desk.cpp
                        libs/engine/discovery.cpp)
  # Maia-3 à part : le réseau (10 Mo) n'est compilé qu'une fois, et son calcul mérite -O3.
  add_library(t64maia STATIC libs/engine/maia.cpp)
  target_include_directories(t64maia PUBLIC libs/engine)
  target_link_libraries(t64maia PUBLIC t64core Qt6::Core)
  target_compile_options(t64maia PRIVATE ${T64_SHADOW_WARNING})
  if(NOT MSVC)
    set_source_files_properties(libs/engine/maia.cpp PROPERTIES COMPILE_OPTIONS "-O3;-fno-math-errno")
  endif()
  qt_add_resources(T64_MAIA_RESOURCES assets/maia/maia.qrc OPTIONS --no-compress)
  target_sources(t64maia PRIVATE ${T64_MAIA_RESOURCES})
  target_link_libraries(t64engine PUBLIC t64core t64maia Qt6::Core)
  target_compile_options(t64engine PRIVATE ${T64_SHADOW_WARNING})
  target_include_directories(t64engine PUBLIC libs/engine)
  add_library(t64analysis libs/analysis/queue.cpp)
  target_include_directories(t64analysis PUBLIC libs/analysis)
  target_link_libraries(t64analysis PUBLIC t64storage t64engine Qt6::Core)
  target_compile_options(t64analysis PRIVATE ${T64_SHADOW_WARNING})
  add_library(t64updates libs/updates/releases.cpp libs/updates/delta.cpp libs/updates/delta_download.cpp libs/updates/install.cpp libs/updates/updater.cpp libs/updates/signature.cpp
              third_party/tweetnacl/tweetnacl.c)
  target_include_directories(t64updates PUBLIC libs/updates PRIVATE third_party/tweetnacl)
  target_link_libraries(t64updates PUBLIC Qt6::Core Qt6::Network Qt6::Concurrent)
  target_compile_options(t64updates PRIVATE ${T64_SHADOW_WARNING})
  # Fathom (MIT), la sonde des tables Syzygy. Compilée en C++ : le projet n'a pas de
  # compilateur C, et Fathom prévoit ce cas.
  add_library(fathom STATIC third_party/fathom/tbprobe.c)
  set_source_files_properties(third_party/fathom/tbprobe.c PROPERTIES LANGUAGE CXX)
  target_include_directories(fathom SYSTEM PUBLIC third_party/fathom)
  set_target_properties(fathom PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_options(fathom PRIVATE /w)
  else()
    target_compile_options(fathom PRIVATE -w)
  endif()
  # CityHash (MIT, Google) : la somme de contrôle que chaque fichier Syzygy porte à sa fin.
  add_library(cityhash STATIC third_party/cityhash/city-c.c)
  set_source_files_properties(third_party/cityhash/city-c.c PROPERTIES LANGUAGE CXX)
  target_include_directories(cityhash SYSTEM PUBLIC third_party/cityhash)
  set_target_properties(cityhash PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_options(cityhash PRIVATE /w /FI${CMAKE_CURRENT_SOURCE_DIR}/third_party/cityhash/msvc_shim.h)
  else()
    target_compile_options(cityhash PRIVATE -w)
  endif()
  add_library(t64content libs/content/content.cpp libs/content/remotefolder.cpp libs/content/biography.cpp libs/content/portraits.cpp libs/content/package.cpp libs/content/online.cpp libs/content/lichess_login.cpp libs/content/lichess_play.cpp libs/content/friend_game.cpp libs/content/puzzles.cpp libs/content/upcoming.cpp libs/content/season.cpp libs/content/sealed.cpp libs/content/direct_link.cpp libs/content/voice_link.cpp libs/content/scanned.cpp libs/content/fide.cpp libs/content/fiderecord.cpp libs/content/national.cpp libs/content/unpack.cpp libs/content/bookfile.cpp libs/content/entrants.cpp libs/content/explorer.cpp libs/content/syzygy.cpp libs/content/syzygy_download.cpp libs/content/broadcasts.cpp libs/content/syncbundle.cpp)
  target_include_directories(t64content PUBLIC libs/content)
  target_link_libraries(t64content PUBLIC t64core Qt6::Core Qt6::Network Qt6::Concurrent PRIVATE LibArchive::LibArchive fathom cityhash)
  target_compile_options(t64content PRIVATE ${T64_SHADOW_WARNING})
  # Les livres en PDF : Qt PDF les dessine et en lit le texte. Sans ce module, Trait64 se
  # construit quand même et n'en montre que le texte, par pdftotext.
  find_package(Qt6 QUIET COMPONENTS Pdf)
  if(NOT TARGET Qt6::Pdf)
    find_package(Qt6Pdf QUIET) # posé à côté de Qt, comme dans Flatpak
  endif()
  if(TARGET Qt6::Pdf)
    target_link_libraries(t64content PUBLIC Qt6::Pdf)
    target_compile_definitions(t64content PUBLIC T64_HAVE_PDF)
    message(STATUS "Livres PDF : pages et texte (Qt PDF)")
  else()
    message(STATUS "Livres PDF : texte seul, Qt PDF est absent")
  endif()
  if(T64_FUZZING)
    add_executable(fuzz tests/fuzz.cpp)
    target_link_libraries(fuzz PRIVATE t64content t64storage t64engine)
    target_link_options(fuzz PRIVATE -fsanitize=fuzzer)
  endif()
  # Le code de l'application, compilé une seule fois pour le programme et pour ses tests.
  add_library(t64app OBJECT
    app/controller.cpp app/features.cpp app/appearance.cpp app/sounds.cpp app/reliability.cpp
    app/content.cpp app/search.cpp app/imports.cpp app/repertoires.cpp app/repertoire_tasks.cpp app/repertoire_exam.cpp app/repertoire_plan.cpp app/second_look.cpp app/comments.cpp app/rounds.cpp app/season.cpp app/files.cpp app/moves.cpp app/engine_play.cpp app/cards.cpp app/review.cpp app/timed_games.cpp app/exports.cpp
    app/repertoire_scan.cpp app/following.cpp app/shelves.cpp app/xfcc.cpp app/correspondence.cpp
    app/extensions.cpp app/electronic_board.cpp app/eboards.cpp app/clocks.cpp
    app/preparation.cpp app/analyses.cpp app/puzzles.cpp app/quizzes.cpp app/coaching.cpp
    app/discover.cpp app/device.cpp app/anatomy.cpp app/stage.cpp app/simul.cpp app/bughouse.cpp app/rivals.cpp app/portable.cpp
    app/scoresheet_reader.cpp app/variants.cpp app/accounts.cpp app/profiles.cpp app/fide_record.cpp app/reports.cpp app/compositions.cpp app/live.cpp
    app/stoyko.cpp app/print.cpp app/handouts.cpp app/tables_play.cpp app/gamepad.cpp app/usb_backup.cpp app/diagram_reader.cpp app/book_reader.cpp app/annotations.cpp app/opponent.cpp app/opponent_plan.cpp app/reference.cpp
    app/sync.cpp app/rows_model.cpp app/voice_input.cpp app/voice.cpp app/club.cpp
    app/reading.cpp app/comfort.cpp app/lessons.cpp app/childhood.cpp app/entrants.cpp app/nearby.cpp
    app/headless.cpp app/links.cpp app/deepening.cpp app/repertoire_ideas.cpp
    app/opening_study.cpp app/remote_engine.cpp app/engines.cpp app/second_opinion.cpp app/exercises.cpp app/course.cpp app/phrase.cpp app/watched.cpp app/series.cpp app/teaching.cpp app/arenas.cpp app/repertoire_plus.cpp app/practice.cpp app/maia.cpp app/league.cpp app/portraits.cpp app/opening_names.cpp app/terrains.cpp app/mistakes.cpp app/upcoming.cpp app/together.cpp app/direct_sync.cpp app/sync_data.cpp app/club_quiz.cpp app/voice_call.cpp app/broadcast_push.cpp app/board_photo.cpp
    app/screen_capture.cpp)
  set_target_properties(t64app PROPERTIES POSITION_INDEPENDENT_CODE ON)
  # controller.h et ce qu'il inclut se lisaient soixante-dix fois : une seule suffit.
  target_precompile_headers(t64app PRIVATE app/controller.h <QtConcurrentRun>)
  target_include_directories(t64app PUBLIC app)
  # Le décodeur MP3 des sons personnels (domaine public, CC0).
  target_include_directories(t64app SYSTEM PRIVATE third_party/minimp3)
  target_link_libraries(t64app PUBLIC t64analysis t64storage t64engine t64updates t64content Qt6::Gui Qt6::Quick Qt6::QuickControls2 Qt6::Qml Qt6::Concurrent)
  target_compile_options(t64app PRIVATE ${T64_SHADOW_WARNING})
  qt_add_executable(trait64 app/main.cpp app/startup.cpp app/startup.h)
  target_link_libraries(trait64 PRIVATE t64app)
  # Windows ne donne qu'un mégaoctet de pile : autant que Linux, pour les pages très imbriquées.
  if(MSVC)
    target_link_options(trait64 PRIVATE /STACK:8388608)
  endif()
  # Les sons passent par le système (app/sounds.cpp). Sous Linux, le client PulseAudio vit
  # dans un module chargé à l'exécution : le programme ne s'y lie pas et démarre sans lui.
  set(T64_SOUND_LIBRARIES)
  if(WIN32)
    set(T64_SOUND_LIBRARIES winmm)
  elseif(APPLE)
    set(T64_SOUND_LIBRARIES "-framework AudioToolbox" "-framework CoreFoundation")
  elseif(NOT ANDROID)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
      pkg_check_modules(T64_PULSE QUIET IMPORTED_TARGET libpulse-simple)
    endif()
    if(T64_PULSE_FOUND)
      find_package(Threads REQUIRED)
      add_library(t64sound MODULE app/sound_module.cpp)
      set_target_properties(t64sound PROPERTIES PREFIX "" AUTOMOC OFF CXX_VISIBILITY_PRESET hidden)
      target_link_libraries(t64sound PRIVATE PkgConfig::T64_PULSE Threads::Threads)
      install(TARGETS t64sound LIBRARY DESTINATION lib/trait64)
    endif()
  endif()
  target_link_libraries(t64app PUBLIC ${T64_SOUND_LIBRARIES})
  # L'annonce des coups passe par la voix du système (speech-dispatcher, SAPI, AVSpeech) ;
  # sans le module Qt TextToSpeech, Trait64 se construit quand même, sans annonce.
  find_package(Qt6 QUIET COMPONENTS TextToSpeech)
  if(TARGET Qt6::TextToSpeech)
    target_link_libraries(t64app PUBLIC Qt6::TextToSpeech)
    target_compile_definitions(t64app PUBLIC T64_HAVE_SPEECH)
  endif()
  # Les échiquiers électroniques : le port série (DGT, Millennium) et le Bluetooth (Chessnut,
  # Millennium). Sans ces modules, Trait64 se construit quand même et le dit dans la fenêtre.
  find_package(Qt6 QUIET COMPONENTS SerialPort)
  # La capture d'écran sous Wayland se demande au bureau, par D-Bus.
  if(UNIX AND NOT APPLE AND NOT ANDROID)
    find_package(Qt6 QUIET COMPONENTS DBus)
  endif()
  find_package(Qt6 QUIET COMPONENTS Bluetooth)
  if(TARGET Qt6::SerialPort)
    target_link_libraries(t64app PUBLIC Qt6::SerialPort)
    target_compile_definitions(t64app PUBLIC T64_HAVE_SERIAL)
  endif()
  if(UNIX AND NOT APPLE AND NOT ANDROID AND TARGET Qt6::DBus)
    target_link_libraries(t64app PUBLIC Qt6::DBus)
    target_compile_definitions(t64app PUBLIC T64_HAVE_DBUS)
  endif()
  if(TARGET Qt6::Bluetooth)
    target_link_libraries(t64app PUBLIC Qt6::Bluetooth)
    target_compile_definitions(t64app PUBLIC T64_HAVE_BLUETOOTH)
  endif()
  # Chaque système va chercher l'icône ailleurs : Linux dans le fichier .desktop, macOS
  # dans Resources à condition qu'Info.plist la nomme, Windows dans le binaire lui-même.
  if(APPLE)
    # Sans cela, macOS reçoit un exécutable nu : pas de nom lisible, pas d'icône, et
    # rien que macdeployqt puisse emporter. Le paquet est la forme attendue là-bas.
    target_sources(trait64 PRIVATE assets/trait64.icns)
    set_source_files_properties(assets/trait64.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(trait64 PROPERTIES
      MACOSX_BUNDLE TRUE
      MACOSX_BUNDLE_BUNDLE_NAME "Trait64"
      MACOSX_BUNDLE_GUI_IDENTIFIER "org.trait64.Trait64"
      MACOSX_BUNDLE_ICON_FILE "trait64.icns"
      # Le gabarit de CMake, plus la phrase que macOS montre avant d'ouvrir le micro.
      MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in"
      # Apple attend trois nombres dans la version courte ; le détail du canal de
      # développement tient dans l'autre, que le Finder affiche entre parenthèses.
      MACOSX_BUNDLE_BUNDLE_VERSION "${T64_RELEASE_VERSION}"
      MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
  elseif(WIN32)
    target_sources(trait64 PRIVATE assets/trait64.rc)
  endif()
  file(GLOB_RECURSE T64_ASSETS CONFIGURE_DEPENDS assets/sounds/*.wav assets/guide/*.md assets/icons/*.svg assets/app/*.png assets/flags/*.png assets/pieces/*.svg assets/openings/*.tsv assets/names/*.txt assets/names/*.tsv assets/lessons/*.json assets/content/* assets/fonts/*.ttf assets/fonts/*.otf)
  set(T64_QML ui/BookSheet.qml ui/BookPanel.qml ui/Catalog.qml ui/CatalogShelves.qml ui/SyzygyTables.qml ui/Spoken.js ui/Chances.js ui/World.js ui/WorldMap.qml ui/HumanPanel.qml ui/HumanOrMachine.qml ui/MaiaDialog.qml ui/MaiaBanner.qml ui/StartupProblem.qml ui/Terrains.qml ui/EndingReport.qml ui/OnlinePlay.qml ui/Upcoming.qml ui/Together.qml ui/MoveNotebook.qml ui/TDialog.qml ui/UserPalette.qml ui/TComboBox.qml ui/TTextField.qml ui/TTextArea.qml ui/TCheckBox.qml ui/TRadio.qml ui/TSpinBox.qml ui/T64Sidebar.qml ui/T64Icon.qml ui/AnalysisQueue.qml ui/Preparation.qml ui/SurprisePosition.qml ui/TwinGames.qml ui/BatchReport.qml ui/TravelFile.qml ui/TwoPlayers.qml ui/TableNote.qml ui/Repertoires.qml ui/Imports.qml ui/Downloads.qml ui/EngineOptions.qml ui/Home.qml ui/TTabBar.qml ui/TTabButton.qml ui/Main.qml ui/Board.qml ui/TButton.qml ui/Piece.qml ui/PositionEditor.qml ui/Review.qml ui/Players.qml ui/Updates.qml ui/CompareEngines.qml ui/Tournament.qml ui/Puzzles.qml ui/PuzzleThemes.qml ui/Accounts.qml ui/ReviewImported.qml ui/AccuracyPanel.qml ui/Profiles.qml ui/SkillDashboard.qml ui/EvalBar.qml ui/EvalGraph.qml ui/SkillReport.qml ui/ProfilePage.qml ui/StudiesPage.qml ui/StudyCover.qml ui/PlayerName.qml ui/Avatar.qml ui/MoveQuality.qml ui/OpeningReport.qml ui/GamePreview.qml ui/StudyExplorer.qml ui/OnlineExplorer.qml ui/Coordinates.qml ui/Endgames.qml ui/Shortcuts.qml ui/Backups.qml ui/Guide.qml ui/TChip.qml ui/Crosstable.qml ui/Names.qml ui/Live.qml ui/MiniBoard.qml ui/TextZoom.qml ui/TournamentFinder.qml ui/LibraryCharts.qml ui/PositionQr.qml ui/Stoyko.qml ui/Plans.qml ui/Similar.qml ui/PanelWindow.qml ui/DockStack.qml ui/DockColumn.qml ui/TagsDialog.qml ui/OpponentPrep.qml ui/OpponentPlan.qml ui/ReferenceShelf.qml ui/PersonalStats.qml ui/TournamentLog.qml ui/ClubTournament.qml ui/MindTraining.qml ui/Series.qml ui/Records.qml ui/PuzzleNote.qml ui/MindHurry.qml ui/MindNet.qml ui/MindOrder.qml ui/MindMemory.qml ui/MindDefence.qml ui/MindFollow.qml ui/MindSteps.qml ui/MindJudge.qml ui/BoardXray.qml ui/OwnAnalysis.qml ui/Simul.qml ui/Bughouse.qml ui/Rivals.qml ui/StreamOverlay.qml ui/MatchSheet.qml ui/Novelties.qml ui/Scoresheet.qml ui/Portable.qml ui/MindCalm.qml ui/Formations.qml ui/TrainingSession.qml ui/Performances.qml ui/WeekPlan.qml ui/ToolbarEditor.qml ui/NextRound.qml ui/PhoneEntry.qml ui/MoveBoard.qml ui/BoardKeys.qml ui/MindLadder.qml ui/MindOnly.qml ui/MindClock.qml ui/MindComposition.qml ui/Fatigue.qml ui/SliceCompare.qml ui/RatingCareer.qml ui/OpponentRecord.qml ui/NationalPicker.qml ui/EloCalculator.qml ui/RepertoireScan.qml ui/RepertoireExam.qml ui/BeforeGame.qml ui/OpeningPicker.qml ui/FollowedPlayers.qml ui/Bookmarks.qml ui/ElectronicBoard.qml ui/Correspondence.qml ui/Extensions.qml ui/Variants.qml ui/VariationTree.qml ui/SyncDialog.qml ui/Ribbon.qml ui/BasesPage.qml ui/MergeBases.qml ui/InterfaceSettings.qml ui/LazyDialog.qml ui/LazyPage.qml ui/EmptyState.qml ui/QuestionEditor.qml ui/LossFindings.qml ui/SquareHeatmaps.qml ui/RatingHistory.qml ui/OpeningLines.qml ui/OtbGameDialog.qml ui/ResultBar.qml ui/Rows.qml ui/MobileMain.qml ui/PhoneTile.qml ui/PhoneTabs.qml ui/PhoneTools.qml ui/PhonePage.qml ui/PhoneHome.qml ui/PhonePlay.qml ui/PhoneBoard.qml ui/PhoneLibrary.qml ui/SettingsPage.qml ui/SettingsGeneral.qml ui/SettingsLook.qml ui/SettingsBoard.qml ui/SettingsSounds.qml ui/SettingsEngine.qml ui/SettingsAnalysis.qml ui/SettingsPractice.qml ui/SettingsData.qml ui/AmbiancePicker.qml ui/TrainingStatus.qml ui/DayPlan.qml ui/QuickTour.qml ui/ChessClock.qml ui/OpeningQuiz.qml ui/GuessElo.qml ui/MatePatterns.qml ui/BoardChallenges.qml ui/ActivityPanel.qml ui/Activity.qml ui/DayGame.qml ui/GameSummary.qml ui/BookReader.qml ui/ScreenCapture.qml ui/NameField.qml ui/TabsMenu.qml ui/Lessons.qml ui/LearnLine.qml ui/LevelPath.qml ui/Entrants.qml ui/OpeningWheel.qml ui/Nearby.qml ui/ClubScreen.qml ui/LibraryPage.qml ui/AnalysisPage.qml ui/EnginePanel.qml ui/NotesPanel.qml ui/ReportProblem.qml ui/ScrollPage.qml ui/TreePanel.qml ui/GamesPanel.qml ui/TournamentDay.qml ui/BoardPhoto.qml ui/Playouts.qml ui/Practical.qml ui/ComparePlayers.qml ui/YearReview.qml ui/MindIntuition.qml ui/MindThreat.qml ui/MindBlunder.qml ui/League.qml ui/BoardPortrait.qml ui/TrainingPage.qml ui/ToolsPage.qml ui/HistoryButtons.qml ui/CommandsMenu.qml ui/LinePreview.qml ui/MovePicker.qml ui/DeepAnalysis.qml ui/GamePeek.qml ui/SideTrees.qml ui/RepertoirePlan.qml ui/OpeningSheet.qml ui/AskStats.qml ui/InterestingGames.qml ui/TryMove.qml ui/DepthTrail.qml ui/ComparePositions.qml ui/GameTimeline.qml ui/RemoteEngine.qml ui/EnginePicker.qml ui/EngineMenu.qml ui/Coach.qml ui/Homework.qml ui/Journal.qml ui/ClubTeams.qml ui/Arenas.qml ui/Versions.qml ui/Programme.qml ui/MindVoice.qml ui/EnginesDialog.qml ui/EngineSpeed.qml ui/TimeGraph.qml ui/SettingsDialog.qml ui/PlayDialog.qml ui/AdvancedSearch.qml ui/BaseCleanup.qml ui/BaseReport.qml ui/SearchChain.qml ui/Understood.js ui/ShareImage.qml ui/SettingsFinder.qml)
  # Les QML sont compilés avec l'application : le premier lancement n'a plus à le faire.
  function(t64_add_ui target)
    qt_add_qml_module(${target} URI Trait64 VERSION 1.0 RESOURCE_PREFIX / NO_RESOURCE_TARGET_PATH
                      OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/${target}" QML_FILES ${T64_QML})
    qt_add_resources(${target} "${target}_resources" PREFIX "/" BASE "${CMAKE_CURRENT_SOURCE_DIR}"
                     FILES translations/en.json translations/es.json translations/de.json translations/it.json translations/pt.json translations/nl.json translations/ru.json translations/uk.json translations/pl.json translations/cs.json translations/tr.json translations/el.json translations/uz.json translations/zh.json ${T64_ASSETS} assets/trait64.svg assets/demo.pgn assets/extension.js)
    # Notre étiquette, là où Qt cherche ses modules.
    qt_add_resources(${target} "${target}_style" PREFIX "/qt-project.org/imports" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/style"
                     FILES assets/style/Trait64Style/qmldir assets/style/Trait64Style/Label.qml)
  endfunction()
  t64_add_ui(trait64)
  if(ANDROID)
    # L'APK : le manifeste de packaging/android, un numéro de version croissant tiré de la
    # version (1.2.3 → 10203), et Stockfish posé parmi les bibliothèques natives.
    string(REGEX MATCH "^([0-9]+)\\.([0-9]+)\\.([0-9]+)" t64_numbers "${T64_RELEASE_VERSION}")
    math(EXPR t64_version_code "${CMAKE_MATCH_1} * 10000 + ${CMAKE_MATCH_2} * 100 + ${CMAKE_MATCH_3}")
    set_target_properties(trait64 PROPERTIES
      QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_SOURCE_DIR}/packaging/android"
      QT_ANDROID_PACKAGE_NAME "io.github.simzygit.trait64"
      QT_ANDROID_VERSION_NAME "${T64_RELEASE_VERSION}"
      QT_ANDROID_VERSION_CODE "${t64_version_code}"
      QT_ANDROID_MIN_SDK_VERSION 28
      QT_ANDROID_TARGET_SDK_VERSION 34)
    # Qt pour Android n'apporte pas OpenSSL : sans ces deux bibliothèques, aucune adresse
    # https ne répond, donc ni base, ni compte, ni mise à jour.
    set(T64_ANDROID_OPENSSL "" CACHE PATH "Folder holding libcrypto_3.so and libssl_3.so for Android")
    if(T64_ANDROID_OPENSSL)
      set_property(TARGET trait64 PROPERTY QT_ANDROID_EXTRA_LIBS
        "${T64_ANDROID_OPENSSL}/libcrypto_3.so" "${T64_ANDROID_OPENSSL}/libssl_3.so")
    else()
      message(WARNING "T64_ANDROID_OPENSSL est vide : l'application n'aura pas accès au réseau")
    endif()
    # Stockfish est un exécutable, pas une bibliothèque : déclaré dans QT_ANDROID_EXTRA_LIBS,
    # Qt le chargerait au lancement et l'application se fermerait aussitôt. Il est donc posé
    # dans le dossier libs/ d'une copie du paquet : Gradle l'emporte, extrait à
    # l'installation (exécutable), sans que Qt ne cherche à le charger.
    set(T64_ANDROID_STOCKFISH "" CACHE FILEPATH "Stockfish for Android, renamed libstockfish.so")
    set(T64_ANDROID_FAIRY "" CACHE FILEPATH "Fairy-Stockfish for Android, renamed libfairystockfish.so")
    if(T64_ANDROID_STOCKFISH)
      set(t64_package "${CMAKE_BINARY_DIR}/android-package")
      file(REMOVE_RECURSE "${t64_package}")
      file(COPY "${CMAKE_SOURCE_DIR}/packaging/android/" DESTINATION "${t64_package}")
      file(MAKE_DIRECTORY "${t64_package}/libs/${ANDROID_ABI}")
      file(COPY_FILE "${T64_ANDROID_STOCKFISH}" "${t64_package}/libs/${ANDROID_ABI}/libstockfish.so")
      if(T64_ANDROID_FAIRY)
        file(COPY_FILE "${T64_ANDROID_FAIRY}" "${t64_package}/libs/${ANDROID_ABI}/libfairystockfish.so")
      endif()
      # Tesseract, pour les livres scannés : même chemin que Stockfish, et ses langues à côté.
      set(T64_ANDROID_TESSERACT "" CACHE PATH "Folder made by packaging/android/tesseract.sh")
      if(T64_ANDROID_TESSERACT)
        file(COPY_FILE "${T64_ANDROID_TESSERACT}/libtesseract.so" "${t64_package}/libs/${ANDROID_ABI}/libtesseract.so")
        file(GLOB t64_languages "${T64_ANDROID_TESSERACT}/*.traineddata" "${T64_ANDROID_TESSERACT}/LICENSE-*")
        file(COPY ${t64_languages} DESTINATION "${t64_package}/assets/tessdata")
      endif()
      set_property(TARGET trait64 PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR "${t64_package}")
    endif()
  endif()
  if(BUILD_TESTING)
    add_executable(content_tests tests/content_tests.cpp)
    target_link_libraries(content_tests PRIVATE t64content t64engine Qt6::Test LibArchive::LibArchive)
    qt_add_resources(content_tests "content_test_resources" PREFIX "/" BASE "${CMAKE_CURRENT_SOURCE_DIR}" FILES assets/content/catalog.json assets/content/PlentyChess-LICENSE.txt)
    add_test(NAME content COMMAND content_tests)
    add_executable(online_tests tests/online_tests.cpp)
    target_link_libraries(online_tests PRIVATE t64content Qt6::Test)
    target_compile_definitions(online_tests PRIVATE T64_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests")
    add_test(NAME online COMMAND online_tests)
    set_tests_properties(online PROPERTIES TIMEOUT 60)
    set_tests_properties(content PROPERTIES TIMEOUT 90)
    add_executable(update_tests tests/update_tests.cpp)
    target_link_libraries(update_tests PRIVATE t64updates Qt6::Test)
    add_test(NAME updates COMMAND update_tests)
    set_tests_properties(updates PROPERTIES TIMEOUT 30)
    add_executable(storage_tests tests/storage_tests.cpp)
    target_link_libraries(storage_tests PRIVATE t64storage Qt6::Test SQLite::SQLite3)
    target_compile_definitions(storage_tests PRIVATE T64_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests")
    add_test(NAME storage COMMAND storage_tests)
    add_executable(damaged_tests tests/damaged_tests.cpp)
    target_link_libraries(damaged_tests PRIVATE t64storage)
    target_compile_definitions(damaged_tests PRIVATE T64_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests")
    add_test(NAME damaged_files COMMAND damaged_tests)
    set_tests_properties(damaged_files PROPERTIES TIMEOUT 300)
    # Près d’une minute sur les machines Windows de GitHub : 52 à 56 s mesurées.
    set_tests_properties(storage PROPERTIES TIMEOUT 180)
    add_executable(repertoire_tests tests/repertoire_tests.cpp)
    target_link_libraries(repertoire_tests PRIVATE t64storage Qt6::Test)
    add_test(NAME repertoires COMMAND repertoire_tests)
    set_tests_properties(repertoires PROPERTIES TIMEOUT 60)
    add_executable(import_tests tests/import_tests.cpp)
    target_link_libraries(import_tests PRIVATE t64storage Qt6::Test)
    add_test(NAME resumable_import COMMAND import_tests)
    set_tests_properties(resumable_import PROPERTIES TIMEOUT 60)
    add_executable(analysis_tests tests/analysis_tests.cpp)
    target_link_libraries(analysis_tests PRIVATE t64analysis Qt6::Test)
    add_test(NAME persistent_analysis COMMAND analysis_tests)
    set_tests_properties(persistent_analysis PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90)
    add_executable(engine_tests tests/engine_tests.cpp)
    target_link_libraries(engine_tests PRIVATE t64engine Qt6::Test)
    add_test(NAME engine COMMAND engine_tests)
    set_tests_properties(engine PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
    add_test(NAME desktop_smoke COMMAND trait64 --smoke-test)
    if(Python3_EXECUTABLE AND UNIX AND NOT APPLE)
      add_test(NAME headless COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_headless.py $<TARGET_FILE:trait64>)
      set_tests_properties(headless PROPERTIES TIMEOUT 120)
      add_test(NAME startup COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_startup.py $<TARGET_FILE:trait64>)
    endif()
    set_tests_properties(desktop_smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 20)
    # Le téléphone, langue changée puis fenêtre redimensionnée au démarrage : ce trajet précis
    # plantait dans les mises en page de Qt (selon le rythme de la machine, pas à chaque fois).
    add_test(NAME phone_smoke COMMAND trait64 --smoke-test)
    set_tests_properties(phone_smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;T64_MOBILE=1;T64_SCREENSHOT=${CMAKE_CURRENT_BINARY_DIR}/phone-smoke.png;T64_SCREENSHOT_WIDTH=390;T64_SCREENSHOT_HEIGHT=780;QT_SCALE_FACTOR=2;T64_SCREENSHOT_DATA=${CMAKE_CURRENT_BINARY_DIR}/phone-smoke;T64_SCREENSHOT_LANGUAGE=es;T64_SCREENSHOT_PAGE=2;T64_SCREENSHOT_MOVES=e2e4" TIMEOUT 60)
    qt_add_executable(desktop_tests tests/desktop_tests.cpp tests/workshop_checks.cpp tests/handy_checks.cpp tests/training_checks.cpp tests/play_checks.cpp tests/club_checks.cpp tests/library_checks.cpp tests/reading_checks.cpp tests/comfort_checks.cpp tests/lesson_checks.cpp tests/absurd_checks.cpp)
    target_compile_definitions(desktop_tests PRIVATE T64_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_link_libraries(desktop_tests PRIVATE t64app Qt6::Test)
    if(MSVC)
        # Cette même fonction y prend 935 Ko de pile à elle seule.
        target_link_options(desktop_tests PRIVATE /STACK:8388608)
    else()
        # Une seule fonction de cinq mille lignes : l'optimiser prenait des minutes pour rien.
        set_source_files_properties(tests/desktop_tests.cpp PROPERTIES COMPILE_OPTIONS "-O0")
    endif()
    t64_add_ui(desktop_tests)
    add_test(NAME move_notebook COMMAND desktop_tests --move-notebook)
    # La notation d'une longue partie se reconstruit à chaque coup : sous ASan/UBSan,
    # sans optimisation, le test frôlait la minute.
    if(T64_SANITIZERS)
      set(T64_NOTEBOOK_TIMEOUT 180)
      # Sous ASan/UBSan, sans optimisation, la sonde de mise en page et les interactions
      # (une vingtaine de dialogues, deux appareils synchronisés…) passent leur délai
      # ordinaire sans rien bloquer : on leur laisse trois fois plus.
      set(T64_LAYOUT_TIMEOUT 360)
      set(T64_INTERACTIONS_TIMEOUT 900)
    else()
      set(T64_NOTEBOOK_TIMEOUT 60)
      set(T64_LAYOUT_TIMEOUT 120)
      set(T64_INTERACTIONS_TIMEOUT 300)
    endif()
    set_tests_properties(move_notebook PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT ${T64_NOTEBOOK_TIMEOUT})
    add_test(NAME desktop_layout COMMAND desktop_tests --ui-layout)
    set_tests_properties(desktop_layout PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT ${T64_LAYOUT_TIMEOUT})
    # Les fenêtres partagées avec Android, à la largeur d'un téléphone.
    add_test(NAME phone_walk COMMAND desktop_tests --mobile-walk)
    set_tests_properties(phone_walk PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 120)
    # Chaque fenêtre, sans souris ni écran : Tab, et ce qu'entend un lecteur d'écran.
    add_test(NAME keyboard_walk COMMAND desktop_tests --keyboard-walk)
    set_tests_properties(keyboard_walk PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 120)
    # Le parcours des études à vrais clics : dossier, fichier, recueil, aperçu, dialogues.
    add_test(NAME study_walk COMMAND desktop_tests --explorer-walk)
    set_tests_properties(study_walk PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 120)
    # Le budget d'une image vaut pour une machine au repos ; les exécuteurs partagés et
    # les sanitizers sont plusieurs fois plus lents, sans que l'échiquier y soit pour rien.
    add_test(NAME board_walk COMMAND desktop_tests --board-walk)
    set_tests_properties(board_walk PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;T64_FRAME_BUDGET=150" TIMEOUT 120)
    add_test(NAME desktop_interactions COMMAND desktop_tests)
    add_test(NAME desktop_handy COMMAND desktop_tests --handy)
    set_tests_properties(desktop_handy PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 300)
    add_test(NAME desktop_workshop COMMAND desktop_tests --workshop)
    set_tests_properties(desktop_workshop PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 300)
    add_test(NAME desktop_library COMMAND desktop_tests --library)
    set_tests_properties(desktop_library PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 300)
    add_test(NAME desktop_training COMMAND desktop_tests --training)
    set_tests_properties(desktop_training PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 300)
    add_test(NAME desktop_play COMMAND desktop_tests --play)
    set_tests_properties(desktop_play PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 300)
    add_test(NAME desktop_club COMMAND desktop_tests --club)
    set_tests_properties(desktop_club PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 300)
    add_test(NAME desktop_reading COMMAND desktop_tests --reading)
    set_tests_properties(desktop_reading PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 300)
    add_test(NAME desktop_absurd COMMAND desktop_tests --absurd)
    set_tests_properties(desktop_absurd PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 300)
    foreach(screen desktop phone)
      add_test(NAME ${screen}_random_clicks COMMAND desktop_tests --random-clicks --${screen})
      set_tests_properties(${screen}_random_clicks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 180)
    endforeach()
    # Le scénario par défaut traverse toute l'application : il lui faut nettement plus
    # de temps que les scénarios ciblés ci-dessus, surtout sous sanitizers.
    set_tests_properties(desktop_interactions PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT ${T64_INTERACTIONS_TIMEOUT})
  endif()
  # BUNDLE ne concerne que macOS, où la cible est un paquet depuis qu'elle porte
  # MACOSX_BUNDLE ; RUNTIME reste la destination sur les autres systèmes.
  install(TARGETS trait64 RUNTIME DESTINATION bin BUNDLE DESTINATION . LIBRARY DESTINATION lib)
  install(FILES assets/trait64.desktop DESTINATION share/applications)
  # « debian12 » ou « debian13 » : la mise à jour reprend le même paquet, y compris sous Ubuntu.
  if(T64_PACKAGE_TAG)
    file(WRITE "${CMAKE_BINARY_DIR}/package" "${T64_PACKAGE_TAG}\n")
    install(FILES "${CMAKE_BINARY_DIR}/package" DESTINATION share/trait64)
  endif()
  install(FILES assets/trait64.svg DESTINATION share/icons/hicolor/scalable/apps)
  install(DIRECTORY assets/pieces/ DESTINATION share/doc/trait64/pieces FILES_MATCHING PATTERN "*.txt" PATTERN "*.md")
  install(FILES assets/openings/README.upstream.md assets/openings/LICENSE-CC0.txt DESTINATION share/doc/trait64/openings)
  install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION share/doc/trait64)
  set(CPACK_PACKAGE_NAME trait64)
  set(CPACK_PACKAGE_CONTACT "Sïmzy — Trait64")
  set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
      "Chess database, engine analysis and opening preparation")
  set(CPACK_DEBIAN_PACKAGE_SECTION games)
  string(REPLACE "-" "~" CPACK_PACKAGE_VERSION "${T64_RELEASE_VERSION}")
  set(CPACK_GENERATOR "DEB;TGZ")
  set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
  set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
  set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
  set(CPACK_DEBIAN_PACKAGE_DEPENDS "qml6-module-qtquick, qml6-module-qtquick-controls, qml6-module-qtquick-layouts, qml6-module-qtquick-dialogs, qml6-module-qt-labs-folderlistmodel, qml6-module-qtquick-templates, qml6-module-qtquick-window, qml6-module-qtqml-workerscript, qml6-module-qtqml, qml6-module-qtqml-models, libqt6sql6-sqlite, fonts-dejavu-core, libqt6svg6")
  # Ces deux-là seulement : Debian n'empaquette pas « gh », et une recommandation
  # introuvable suffit à faire refuser le paquet par un installateur graphique, là où
  # apt se contente d'un avertissement. L'application n'élève aucun privilège, donc
  # polkit n'a rien à y faire non plus.
  set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "stockfish, fairy-stockfish, qt6-wayland, qt6-speech-speechd-plugin")
  # Bookworm includes libqsvg in libqt6svg6; Trixie Qt 6.8 packages it separately.
  if(Qt6_VERSION VERSION_GREATER_EQUAL "6.8")
    string(APPEND CPACK_DEBIAN_PACKAGE_DEPENDS ", qt6-svg-plugins")
  endif()
  include(CPack)
endif()
