# GrymoiR : construction de l'atelier (docs/atelier.md, § 4).
# Le cœur et grym se construisent avec le Makefile, sans dépendance ; seule la partie Qt passe par CMake.
#   cmake -B construction
#   cmake --build construction
cmake_minimum_required(VERSION 3.16)
project(grymoir_atelier LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Qt 6.4 au moins : la version des distributions Linux courantes (Ubuntu 24.04, Debian 12).
# Svg : les icônes du thème (vendor/lucide), rendues par QSvgRenderer.
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Svg Multimedia Network)

# La transcription des sons (grammaire, § 15.8) : whisper.cpp, épinglé à une version et à l'empreinte de son archive ;
# seulement la bibliothèque, sans ses exemples. GGML_NATIVE à OFF : une application fabriquée tourne sur d'autres
# machines que celle qui l'a construite.
include(FetchContent)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(whisper
    URL https://codeload.github.com/ggml-org/whisper.cpp/tar.gz/refs/tags/v1.9.5
    URL_HASH SHA256=ff1a9053feb509ff9d7729703355541ae9690073a6b1c40eb692c962e0dc1720
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)   # les fichiers extraits datés de l'extraction (politique CMP0135)
FetchContent_MakeAvailable(whisper)

# La séparation des voix (grammaire 3.40, « les voix de x ») : sherpa-onnx v2.0.1 (k2-fsa, Apache 2.0), sa bibliothèque
# prête à l'emploi (avec onnxruntime) et deux modèles, téléchargés ici dans construction/voix, épinglés à leur empreinte.
# L'atelier les charge à l'exécution (src/atelier/voix.cpp) : sans eux, il se construit et tourne, et « les voix de x »
# échoue en le disant. macOS (universel) et Linux x86-64 ; Windows : pas encore (la publication de sherpa-onnx n'a pas
# d'archive « win-x64-shared » sous ce nom, relevé le 17 novembre 2026). GRYMOIR_VOIX=OFF : rien n'est téléchargé.
option(GRYMOIR_VOIX "Télécharger sherpa-onnx et les modèles des voix" ON)
set(GRYM_VOIX_DOSSIER "${CMAKE_BINARY_DIR}/voix")
if(GRYMOIR_VOIX AND (APPLE OR (UNIX AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")))
    set(GRYM_SHERPA_DEPOT "https://github.com/k2-fsa/sherpa-onnx/releases/download")
    if(APPLE)
        set(GRYM_SHERPA_NOM "sherpa-onnx-v2.0.1-osx-universal2-shared")
        set(GRYM_SHERPA_EMPREINTE "bf6718f708e15390f1da133dd888661a68df270791b178aaf765d4e3f0baa9fe")
    else()
        set(GRYM_SHERPA_NOM "sherpa-onnx-v2.0.1-linux-x64-shared")
        set(GRYM_SHERPA_EMPREINTE "2e823376987c3b6960d50726b6560155e2ad92da0b8b3886325773225ec6bdec")
    endif()
    set(GRYM_VOIX_TELECHARGES "${CMAKE_BINARY_DIR}/voix-telecharges")
    if(NOT EXISTS "${GRYM_VOIX_DOSSIER}/3dspeaker_speech_campplus_sv_en_voxceleb_16k.onnx")
        message(STATUS "Séparation des voix : téléchargement de sherpa-onnx et des modèles (environ 80 Mo)…")
        file(MAKE_DIRECTORY "${GRYM_VOIX_TELECHARGES}")
        set(GRYM_VOIX_OK TRUE)
        # Un téléchargement raté ou une empreinte qui ne correspond pas n'arrêtent pas la construction (4 décembre 2026 :
        # file(DOWNLOAD … EXPECTED_HASH) en faisait une erreur fatale, et le flux « applications » échouait sous macOS et
        # sous Linux pour un fichier que GitHub n'avait pas servi) : l'empreinte se vérifie ici, et l'atelier se construit
        # sans la séparation des voix.
        function(grym_voix_telecharger adresse fichier empreinte)
            file(DOWNLOAD "${adresse}" "${fichier}" STATUS etat)
            list(GET etat 0 code)
            set(lue "")
            if(code EQUAL 0 AND EXISTS "${fichier}")
                file(SHA256 "${fichier}" lue)
            endif()
            if(NOT lue STREQUAL "${empreinte}")
                file(REMOVE "${fichier}")
                set(GRYM_VOIX_OK FALSE PARENT_SCOPE)
                message(WARNING "Séparation des voix : « ${adresse} » n'est pas arrivé entier (${etat} ; empreinte « ${lue} ») ; l'atelier se construit sans elle.")
            endif()
        endfunction()
        grym_voix_telecharger("${GRYM_SHERPA_DEPOT}/v2.0.1/${GRYM_SHERPA_NOM}.tar.bz2" "${GRYM_VOIX_TELECHARGES}/sherpa.tar.bz2"
                              "${GRYM_SHERPA_EMPREINTE}")
        grym_voix_telecharger("${GRYM_SHERPA_DEPOT}/speaker-segmentation-models/sherpa-onnx-pyannote-segmentation-3-0.tar.bz2"
                              "${GRYM_VOIX_TELECHARGES}/segmentation.tar.bz2"
                              "24615ee884c897d9d2ba09bb4d30da6bb1b15e685065962db5b02e76e4996488")
        grym_voix_telecharger("${GRYM_SHERPA_DEPOT}/speaker-recongition-models/3dspeaker_speech_campplus_sv_en_voxceleb_16k.onnx"
                              "${GRYM_VOIX_TELECHARGES}/empreinte.onnx"
                              "98daf9bcf1c8abf3db374fec4c27a5eda7c58705bb3f180d057b085a72a88bb5")   # 4 décembre 2026 : le fichier servi a changé (357a834f… le 17 novembre), accepté par Flaggstaff
        if(GRYM_VOIX_OK)
            file(MAKE_DIRECTORY "${GRYM_VOIX_DOSSIER}")
            execute_process(COMMAND ${CMAKE_COMMAND} -E tar xjf sherpa.tar.bz2 WORKING_DIRECTORY "${GRYM_VOIX_TELECHARGES}")
            execute_process(COMMAND ${CMAKE_COMMAND} -E tar xjf segmentation.tar.bz2 WORKING_DIRECTORY "${GRYM_VOIX_TELECHARGES}")
            file(GLOB GRYM_SHERPA_LIBS "${GRYM_VOIX_TELECHARGES}/${GRYM_SHERPA_NOM}/lib/*sherpa-onnx-c-api*"
                                       "${GRYM_VOIX_TELECHARGES}/${GRYM_SHERPA_NOM}/lib/*onnxruntime*")
            file(COPY ${GRYM_SHERPA_LIBS} DESTINATION "${GRYM_VOIX_DOSSIER}")
            configure_file("${GRYM_VOIX_TELECHARGES}/sherpa-onnx-pyannote-segmentation-3-0/model.onnx" "${GRYM_VOIX_DOSSIER}/pyannote-segmentation-3-0.onnx" COPYONLY)
            configure_file("${GRYM_VOIX_TELECHARGES}/sherpa-onnx-pyannote-segmentation-3-0/LICENSE" "${GRYM_VOIX_DOSSIER}/LICENCE-pyannote-segmentation.txt" COPYONLY)
            configure_file("${GRYM_VOIX_TELECHARGES}/empreinte.onnx" "${GRYM_VOIX_DOSSIER}/3dspeaker_speech_campplus_sv_en_voxceleb_16k.onnx" COPYONLY)
        endif()
    endif()
endif()

# Shine, l'encodeur MP3 de « x en MP3 » (grammaire 3.43 ; vendor/shine, LGPL 2, voir PROVENANCE.md) : pour l'atelier seul.
add_library(grym_shine STATIC vendor/shine/bitstream.c vendor/shine/huffman.c vendor/shine/l3bitstream.c
            vendor/shine/l3loop.c vendor/shine/l3mdct.c vendor/shine/l3subband.c vendor/shine/layer3.c
            vendor/shine/reservoir.c vendor/shine/tables.c)
target_include_directories(grym_shine SYSTEM PUBLIC vendor/shine)
target_compile_options(grym_shine PRIVATE -w)
set_target_properties(grym_shine PROPERTIES POSITION_INDEPENDENT_CODE ON)

# SQLite embarqué, avec les réglages du Makefile (vendor/sqlite, voir PROVENANCE.md).
add_library(grym_sqlite STATIC vendor/sqlite/sqlite3.c)
target_include_directories(grym_sqlite SYSTEM PUBLIC vendor/sqlite)
target_compile_definitions(grym_sqlite PRIVATE SQLITE_THREADSAFE=0 SQLITE_OMIT_LOAD_EXTENSION SQLITE_DQS=0
    SQLITE_DEFAULT_FOREIGN_KEYS=1 SQLITE_OMIT_DEPRECATED SQLITE_DEFAULT_MEMSTATUS=0
    SQLITE_ENABLE_SESSION SQLITE_ENABLE_PREUPDATE_HOOK)
if(UNIX AND NOT APPLE)
    target_link_libraries(grym_sqlite PUBLIC m)
endif()

# Le cœur, tel que le Makefile le compile (variables ANALYSEUR et EXECUTION) : l'atelier l'appelle directement.
add_library(grym_coeur STATIC
    src/chemins.c src/analyseur.c src/compact.c src/arbre.c src/imprimeur.c src/site.c src/decimal.c
    src/lexeur.c src/langues.c src/libelles.c src/messages.c src/chrome.c src/date.c src/texte.c src/teinte.c
    src/natif.c src/json.c src/morse.c src/video.c src/serie.c src/qr.c vendor/qrcodegen/qrcodegen.c src/coffre.c vendor/monocypher/monocypher.c
    src/echeances.c src/mime.c src/textes.c src/compilateur.c src/vm.c src/console.c src/base.c src/bytecode.c src/empreinte.c
    src/veilleur.c)   # 3.64 : l'application joue ses échéances (grym-atelier veiller)
target_include_directories(grym_coeur PUBLIC src)
target_link_libraries(grym_coeur PUBLIC grym_sqlite ${CMAKE_DL_LIBS})   # dlopen : les fonctions C (3.14)
if(UNIX AND NOT APPLE)   # sin, lrint : le morse (morse.c) ; sous macOS et Windows, la bibliothèque du C les a déjà
    target_link_libraries(grym_coeur PUBLIC m)
endif()
if(NOT MSVC)
    target_compile_options(grym_coeur PRIVATE -Wall -Wextra -pedantic $<$<COMPILE_LANGUAGE:C>:-Werror=implicit-function-declaration>)
endif()

add_executable(grym-atelier MACOSX_BUNDLE WIN32
    src/atelier/principal.cpp src/atelier/fenetre.cpp src/atelier/editeur.cpp src/atelier/coloration.cpp
    src/atelier/execution.cpp src/atelier/aide.cpp src/atelier/projet.cpp src/atelier/schema.cpp src/atelier/reecriture.cpp src/atelier/panneau.cpp src/atelier/lien.cpp src/atelier/vue_ecran.cpp src/atelier/arrangement.cpp src/atelier/onglet_ecrans.cpp src/atelier/theme.cpp src/atelier/fabrication.cpp src/atelier/contenu.cpp src/atelier/importation.cpp src/atelier/rapport.cpp src/atelier/transcription.cpp src/atelier/voix.cpp src/atelier/relecture.cpp src/atelier/son.cpp src/atelier/video_son.cpp src/atelier/secours.cpp src/atelier/ecoute.cpp src/atelier/recherche.cpp src/atelier/agenda.cpp src/atelier/ligne_temps.cpp src/atelier/dessins.cpp src/atelier/apercu.cpp src/atelier/courriel.cpp src/atelier/releve.cpp src/atelier/traduction.cpp)
target_link_libraries(grym-atelier PRIVATE grym_coeur Qt6::Widgets Qt6::Svg Qt6::Multimedia Qt6::Network whisper grym_shine)
target_compile_definitions(grym-atelier PRIVATE GRYMOIR_VOIX_CONSTRUCTION="${GRYM_VOIX_DOSSIER}")   # 3.40
# L'aperçu (3.76, chantier 9, H5) : GES (GStreamer Editing Services), s'il est là ; sans lui, l'aperçu le dit dans son cadre
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(GES IMPORTED_TARGET gst-editing-services-1.0 gstreamer-app-1.0 gstreamer-pbutils-1.0 gstreamer-controller-1.0 gstreamer-video-1.0)
endif()
if(GES_FOUND)
    message(STATUS "Aperçu : GES ${GES_gst-editing-services-1.0_VERSION}")
    target_link_libraries(grym-atelier PRIVATE PkgConfig::GES)
    target_compile_definitions(grym-atelier PRIVATE GRYMOIR_GES=1)
    target_sources(grym-atelier PRIVATE src/atelier/moteur_film.cpp)   # l'aperçu du film (grammaire 3.100) rend par le moteur du film
else()
    message(STATUS "Aperçu : sans GES (gst-editing-services-1.0 introuvable)")
endif()
# Windows : l'icône de l'exécutable et le manifeste qui fait lire les chemins en UTF-8 (outils/windows).
if(WIN32)
    enable_language(RC)
    target_sources(grym-atelier PRIVATE outils/windows/grym-atelier.rc)
endif()
# grym-film, le moteur du film (chantier 9 ; docs/film.md) : seulement avec GES. Un programme GrymoiR l'appelle par
# « la sortie de la commande « grym-film » » ; l'atelier le cherche à côté de lui. WIN32 : sans console, que Windows
# ouvrirait pour la fenêtre du rendu ; sa sortie se lit quand même par un tube.
if(GES_FOUND)
    add_executable(grym-film WIN32 src/atelier/grym-film.cpp src/atelier/moteur_film.cpp)
    target_link_libraries(grym-film PRIVATE Qt6::Widgets PkgConfig::GES)
    if(WIN32)
        target_sources(grym-film PRIVATE outils/windows/grym-atelier.rc)
    endif()
endif()
# La grammaire, embarquée : l'aide de l'atelier est toujours celle de sa version (docs/atelier.md, § 6.5).
qt_add_resources(grym-atelier "documentation" PREFIX "/documentation" BASE docs FILES docs/grammaire.md docs/guide.md)
# Le thème (docs/atelier.md, § 5 ter) : jetons et modèle de feuille, polices (OFL 1.1), icônes (ISC et MIT), et leurs licences.
set(GRYM_THEME_FICHIERS src/atelier/theme/grymoir-jetons.json src/atelier/theme/grymoir.qss.modele)
set(GRYM_POLICES
    vendor/atkinson/AtkinsonHyperlegibleNext-Regular.ttf vendor/atkinson/AtkinsonHyperlegibleNext-Italic.ttf
    vendor/atkinson/AtkinsonHyperlegibleNext-SemiBold.ttf vendor/atkinson/AtkinsonHyperlegibleNext-Bold.ttf
    vendor/atkinson/AtkinsonHyperlegibleMono-Regular.ttf vendor/atkinson/AtkinsonHyperlegibleMono-Italic.ttf
    vendor/atkinson/AtkinsonHyperlegibleMono-SemiBold.ttf)
set(GRYM_ICONES vendor/lucide/chevron-down.svg vendor/lucide/check.svg vendor/lucide/calendar.svg vendor/lucide/chevron-left.svg vendor/lucide/chevron-right.svg vendor/lucide/folder-open.svg)
set(GRYM_LICENCES vendor/atkinson/OFL-Next.txt vendor/atkinson/OFL-Mono.txt vendor/lucide/LICENSE vendor/shine/COPYING)
function(grym_ressources_theme cible)
    qt_add_resources(${cible} "${cible}_theme" PREFIX "/theme" BASE src/atelier/theme FILES ${GRYM_THEME_FICHIERS})
    qt_add_resources(${cible} "${cible}_polices" PREFIX "/polices" BASE vendor/atkinson FILES ${GRYM_POLICES})
    qt_add_resources(${cible} "${cible}_icones" PREFIX "/icones" BASE vendor/lucide FILES ${GRYM_ICONES})
    qt_add_resources(${cible} "${cible}_licences" PREFIX "/licences" BASE vendor FILES ${GRYM_LICENCES})
    # Les icônes : celle de l'atelier (fenêtre, sous Linux et Windows) et celle, par défaut, des applications
    # fabriquées dont le projet n'a pas d'image PNG.
    qt_add_resources(${cible} "${cible}_icones_application" PREFIX "/application" BASE outils
        FILES outils/icone/grymoir-atelier.png outils/icone-application.png)
endfunction()
grym_ressources_theme(grym-atelier)
# L'icône de GrymoiR.app (Contents/Resources/GrymoiR.icns) ; sa source : outils/icone/grymoir-atelier.svg.
if(APPLE)
    target_sources(grym-atelier PRIVATE outils/icone/GrymoiR.icns)
    set_source_files_properties(outils/icone/GrymoiR.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
set_target_properties(grym-atelier PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "GrymoiR"
    MACOSX_BUNDLE_GUI_IDENTIFIER "ch.grymoir.atelier"
    MACOSX_BUNDLE_ICON_FILE "GrymoiR.icns"
    # le modèle de CMake, plus NSMicrophoneUsageDescription : sans cette clé, macOS refuse le micro (§ 15.7)
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/outils/Info.plist.in")
if(NOT MSVC)
    target_compile_options(grym-atelier PRIVATE -Wall -Wextra -pedantic)
endif()

# L'accord du micro (micro.h) : AVFoundation sous macOS, la permission de Qt ailleurs (24 octobre 2026)
if(APPLE)
    # compilé comme du C++, en Objective-C++ par « -x objective-c++ » : enable_language(OBJCXX) cassait la configuration
    # d'un dossier de construction déjà configuré (CMAKE_OBJCXX_COMPILE_OBJECT manquant, 24 octobre 2026)
    set(GRYM_MICRO src/atelier/micro.mm)
    set_source_files_properties(src/atelier/micro.mm PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-x;objective-c++;-fblocks")
else()
    set(GRYM_MICRO src/atelier/micro.cpp)
endif()
target_sources(grym-atelier PRIVATE ${GRYM_MICRO})
if(APPLE)
    target_link_libraries(grym-atelier PRIVATE "-framework AVFoundation")
endif()
# La permission du micro de Qt (24 octobre 2026) : sous macOS, un greffon statique que qt_add_executable lie d'office, mais
# pas add_executable ; sans lui, Qt répond « refusé » même quand macOS a dit oui, et l'enregistreur de Qt ne reçoit aucun
# son (le compteur restait à 0:00)
if(APPLE)
    if(TARGET Qt6::QDarwinMicrophonePermissionPlugin)
        qt_import_plugins(grym-atelier INCLUDE Qt6::QDarwinMicrophonePermissionPlugin)
        message(STATUS "Permission du micro de Qt : greffon lié")
    else()
        message(WARNING "Permission du micro de Qt : greffon Qt6::QDarwinMicrophonePermissionPlugin introuvable")
    endif()
endif()

# Essais de l'atelier, sans fenêtre (QT_QPA_PLATFORM=offscreen) : ctest --test-dir construction
enable_testing()
add_executable(test_atelier tests/test_atelier.cpp src/atelier/fenetre.cpp src/atelier/coloration.cpp src/atelier/editeur.cpp
    src/atelier/execution.cpp src/atelier/aide.cpp src/atelier/projet.cpp src/atelier/schema.cpp src/atelier/reecriture.cpp src/atelier/panneau.cpp src/atelier/lien.cpp src/atelier/vue_ecran.cpp src/atelier/arrangement.cpp src/atelier/onglet_ecrans.cpp src/atelier/theme.cpp src/atelier/fabrication.cpp src/atelier/contenu.cpp src/atelier/importation.cpp src/atelier/rapport.cpp src/atelier/transcription.cpp src/atelier/voix.cpp src/atelier/relecture.cpp src/atelier/son.cpp src/atelier/video_son.cpp src/atelier/secours.cpp src/atelier/ecoute.cpp src/atelier/recherche.cpp src/atelier/agenda.cpp src/atelier/ligne_temps.cpp src/atelier/dessins.cpp src/atelier/apercu.cpp src/atelier/courriel.cpp src/atelier/releve.cpp src/atelier/traduction.cpp)
qt_add_resources(test_atelier "documentation_essais" PREFIX "/documentation" BASE docs FILES docs/grammaire.md docs/guide.md)
target_include_directories(test_atelier PRIVATE src/atelier)
target_sources(test_atelier PRIVATE ${GRYM_MICRO})
if(APPLE AND TARGET Qt6::QDarwinMicrophonePermissionPlugin)
    qt_import_plugins(test_atelier INCLUDE Qt6::QDarwinMicrophonePermissionPlugin)
endif()
if(APPLE)
    target_link_libraries(test_atelier PRIVATE "-framework AVFoundation")
endif()
target_link_libraries(test_atelier PRIVATE grym_coeur Qt6::Widgets Qt6::Svg Qt6::Multimedia Qt6::Network whisper grym_shine)
target_compile_definitions(test_atelier PRIVATE GRYMOIR_VOIX_CONSTRUCTION="${GRYM_VOIX_DOSSIER}")   # 3.40
if(GES_FOUND)
    target_link_libraries(test_atelier PRIVATE PkgConfig::GES)
    target_compile_definitions(test_atelier PRIVATE GRYMOIR_GES=1)
    target_sources(test_atelier PRIVATE src/atelier/moteur_film.cpp)
endif()
# le modèle d'essai miniature de whisper.cpp : il se charge et tourne comme un vrai, sans rien transcrire d'utile
target_compile_definitions(test_atelier PRIVATE MODELE_ESSAI="${whisper_SOURCE_DIR}/models/for-tests-ggml-tiny.bin")
grym_ressources_theme(test_atelier)
# Le guide (docs/guide) : ses programmes à écrans se vérifient ici, dans une vraie fenêtre d'exécution.
target_compile_definitions(test_atelier PRIVATE GRYM_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME atelier COMMAND test_atelier)
if(GES_FOUND)
    add_dependencies(test_atelier grym-film)   # l'essai du film le lance, à côté de lui
    add_test(NAME film COMMAND sh ${CMAKE_SOURCE_DIR}/tests/film)
endif()

# Le client SMTP des courriels (§ 22.27), seul, contre un faux serveur local en TLS (tests/courriel, tests/faux_smtp.py)
add_executable(test_courriel tests/test_courriel.cpp src/atelier/courriel.cpp)
target_include_directories(test_courriel PRIVATE src/atelier)
target_link_libraries(test_courriel PRIVATE grym_coeur Qt6::Network)   # 3.158 : un programme envoie par la machine
add_test(NAME courriel COMMAND sh ${CMAKE_SOURCE_DIR}/tests/courriel $<TARGET_FILE:test_courriel> $<TARGET_FILE:grym-atelier>)   # 3.163 : le veilleur
# Le client IMAP de la relève (3.65, § 25.3), seul, contre un faux serveur local en TLS (tests/releve, tests/faux_imap.py)
add_executable(test_releve tests/test_releve.cpp src/atelier/releve.cpp)
target_include_directories(test_releve PRIVATE src/atelier)
target_link_libraries(test_releve PRIVATE Qt6::Network)
add_test(NAME releve COMMAND sh ${CMAKE_SOURCE_DIR}/tests/releve $<TARGET_FILE:test_releve> $<TARGET_FILE:grym-atelier>)
# un essai bloqué échoue au bout de vingt minutes au lieu d'arrêter « ./appliquer » pour de bon (dix jusqu'au 6 décembre
# 2026) ; son guetteur l'arrête avant, au bout de quatre minutes sans vérification, et dit la dernière ligne vérifiée
set_tests_properties(atelier PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;GRYMOIR_ESSAIS=1;GRYMOIR_SANS_APERCU=1" TIMEOUT 1200)
