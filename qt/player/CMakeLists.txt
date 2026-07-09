cmake_minimum_required(VERSION 3.14)
project(ChiptuneMIDIPlayer)

set(CMAKE_CXX_STANDARD 11)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CHIPTUNE_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
set(CHIPTUNE_QT_DIR "${CHIPTUNE_ROOT_DIR}/qt")
set(CHIPTUNE_QT_PLAYER_DIR "${CHIPTUNE_QT_DIR}/player")
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CHIPTUNE_QT_DIR} ${CHIPTUNE_QT_PLAYER_DIR})

#find_package(Qt5 REQUIRED COMPONENTS Widgets Charts Multimedia WinExtras)
find_package(QT NAMES Qt6 Qt5 COMPONENTS Core REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Widgets Charts Multimedia REQUIRED)

if (QT_VERSION_MAJOR EQUAL 5)
    if(WIN32)
       find_package(Qt${QT_VERSION_MAJOR} COMPONENTS WinExtras REQUIRED)
    endif()
endif()

set(ENGINE
    ${CHIPTUNE_ROOT_DIR}/chiptune_common_internal.c
    ${CHIPTUNE_ROOT_DIR}/chiptune_printf_internal.c
    ${CHIPTUNE_ROOT_DIR}/chiptune_oscillator_internal.c
    ${CHIPTUNE_ROOT_DIR}/chiptune_channel_controller_internal.c
    ${CHIPTUNE_ROOT_DIR}/chiptune_envelope_internal.c
    ${CHIPTUNE_ROOT_DIR}/chiptune_event_internal.c
    ${CHIPTUNE_ROOT_DIR}/chiptune_midi_effect_internal.c
    ${CHIPTUNE_ROOT_DIR}/chiptune_midi_note_internal.c
    ${CHIPTUNE_ROOT_DIR}/chiptune_midi_control_change_internal.c
    ${CHIPTUNE_ROOT_DIR}/chiptune_generate_wave_internal.c
    ${CHIPTUNE_ROOT_DIR}/chiptune.c

    ${CHIPTUNE_ROOT_DIR}/chiptune_config_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_midi_define.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_version_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_common_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_printf_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_oscillator_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_channel_controller_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_envelope_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_event_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_midi_effect_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_midi_note_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_midi_control_change_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune_generate_wave_internal.h
    ${CHIPTUNE_ROOT_DIR}/chiptune.h
)


set(APPLICATION_COMMON
    ${CHIPTUNE_QT_DIR}/TuneManager.cpp
    ${CHIPTUNE_QT_DIR}/AudioPlayerPrivate.cpp
    ${CHIPTUNE_QT_DIR}/AudioPlayer.cpp
    ${CHIPTUNE_QT_DIR}/ChiptuneMidiValues.cpp
    ${CHIPTUNE_QT_DIR}/InstrumentTimbreIniFile.cpp
    ${CHIPTUNE_QT_DIR}/WaveChartView.cpp
    ${CHIPTUNE_QT_DIR}/MelodicTimbreFrame.cpp
    ${CHIPTUNE_QT_DIR}/ChannelNodeWidget.cpp
    ${CHIPTUNE_QT_DIR}/ChannelListWidget.cpp

    ${CHIPTUNE_QT_DIR}/TuneManager.h
    ${CHIPTUNE_QT_DIR}/AudioPlayerPrivate.h
    ${CHIPTUNE_QT_DIR}/AudioPlayer.h
    ${CHIPTUNE_QT_DIR}/ChiptuneMidiValues.h
    ${CHIPTUNE_QT_DIR}/InstrumentTimbreIniFile.h
    ${CHIPTUNE_QT_DIR}/WaveChartView.h
    ${CHIPTUNE_QT_DIR}/MelodicTimbreFrame.h
    ${CHIPTUNE_QT_DIR}/ChannelNodeWidget.h
    ${CHIPTUNE_QT_DIR}/ChannelListWidget.h
)

set(APPLICATION_PLAYER
    ${CHIPTUNE_QT_PLAYER_DIR}/MidSongManager.cpp
    ${CHIPTUNE_QT_PLAYER_DIR}/ProgressSlider.cpp
    ${CHIPTUNE_QT_PLAYER_DIR}/PlayerChannelNodeWidget.cpp
    ${CHIPTUNE_QT_PLAYER_DIR}/PlayerSequencerWidget.cpp
    ${CHIPTUNE_QT_PLAYER_DIR}/ChiptuneMidiPlayerWidget.cpp

    ${CHIPTUNE_QT_PLAYER_DIR}/MidSongManager.h
    ${CHIPTUNE_QT_PLAYER_DIR}/ProgressSlider.h
    ${CHIPTUNE_QT_PLAYER_DIR}/PlayerChannelNodeWidget.h
    ${CHIPTUNE_QT_PLAYER_DIR}/PlayerSequencerWidget.h
    ${CHIPTUNE_QT_PLAYER_DIR}/ChiptuneMidiPlayerWidget.h

    ${CHIPTUNE_QT_PLAYER_DIR}/main.cpp
)


set(MID_SONG
    ${CHIPTUNE_ROOT_DIR}/mid_reader/mid_reader.c
    ${CHIPTUNE_ROOT_DIR}/mid_reader/mid_reader.h
    ${CHIPTUNE_ROOT_DIR}/mid_reader/qt/MidSong.cpp
    ${CHIPTUNE_ROOT_DIR}/mid_reader/qt/MidSong.h
)


set(PLAYER_FORMS
    ${CHIPTUNE_QT_PLAYER_DIR}/PlayerChannelNodeWidgetForm.ui
    ${CHIPTUNE_QT_PLAYER_DIR}/ChiptuneMidiPlayerWidgetForm.ui
)

set(COMMON_FORMS
    ${CHIPTUNE_QT_DIR}/ChannelListWidgetForm.ui
    ${CHIPTUNE_QT_DIR}/MelodicTimbreFrameForm.ui
)


if(WIN32)
    set(RESOURCES ${CHIPTUNE_QT_PLAYER_DIR}/ChiptuneMIDIPlayer.rc)
endif()


source_group("Engine" FILES ${ENGINE})
source_group("Application/Common" FILES ${APPLICATION_COMMON})
source_group("Application/Player" FILES ${APPLICATION_PLAYER})
source_group("MidSong" FILES ${MID_SONG})
source_group("Forms/Common" FILES ${COMMON_FORMS})
source_group("Forms/Player" FILES ${PLAYER_FORMS})
if(WIN32)
    source_group("Resources" FILES ${RESOURCES})
endif()

add_executable(ChiptuneMIDIPlayer WIN32
    ${ENGINE} ${APPLICATION_COMMON} ${APPLICATION_PLAYER} ${MID_SONG} ${PLAYER_FORMS} ${COMMON_FORMS})

if(WIN32)
    target_sources(ChiptuneMIDIPlayer PRIVATE ${RESOURCES})
endif()

target_include_directories(ChiptuneMIDIPlayer PRIVATE
    ${CHIPTUNE_QT_PLAYER_DIR}
    ${CHIPTUNE_QT_DIR}
    ${CHIPTUNE_ROOT_DIR})

target_link_libraries(ChiptuneMIDIPlayer
    PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Charts Qt${QT_VERSION_MAJOR}::Multimedia)
if (QT_VERSION_MAJOR EQUAL 5)
    if(WIN32)
        target_link_libraries(ChiptuneMIDIPlayer PRIVATE Qt5::WinExtras)
    endif()
endif()

add_custom_command(TARGET ChiptuneMIDIPlayer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CHIPTUNE_QT_DIR}/icons
        $<TARGET_FILE_DIR:ChiptuneMIDIPlayer>/icons
)
