cmake_minimum_required(VERSION 3.16)
project(scootui VERSION 1.0.0 LANGUAGES CXX)

option(BUILD_TESTING "Build the ScootUI unit and scenario tests" OFF)
include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(DESKTOP_MODE "Build for desktop development with simulator panel (QMapLibre optional)" OFF)

# Escape hatch for build environments that have no QMapLibre (the armhf
# cross-build container, see cross-build.sh). Produces a binary with no map
# rendering. Never set this for a device or Yocto build.
option(SCOOTUI_ALLOW_MISSING_QMAPLIBRE "Configure without QMapLibre instead of failing (reduced build: no map rendering)" OFF)

find_package(Qt6 6.4 REQUIRED COMPONENTS Quick Qml Svg Network Sql Concurrent Multimedia)
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)
find_package(ZLIB REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(HIREDIS REQUIRED hiredis)
pkg_check_modules(ZSTD REQUIRED libzstd)

if(DESKTOP_MODE)
    find_package(QMapLibre QUIET COMPONENTS Core)
    if(NOT QMapLibre_FOUND)
        find_package(QMapLibre QUIET)  # Try legacy (no components)
    endif()
    find_package(Qt6 COMPONENTS QuickControls2 REQUIRED)
else()
    find_package(QMapLibre QUIET COMPONENTS Core)
    if(NOT QMapLibre_FOUND)
        if(SCOOTUI_ALLOW_MISSING_QMAPLIBRE)
            find_package(QMapLibre QUIET)  # Legacy fallback
        else()
            find_package(QMapLibre REQUIRED)  # Legacy fallback
        endif()
    endif()
endif()

# Support both old (QMapLibre::QMapLibre) and new (QMapLibre::Core) target names
if(TARGET QMapLibre::Core)
    set(QMAPLIBRE_TARGET QMapLibre::Core)
elseif(TARGET QMapLibre::QMapLibre)
    set(QMAPLIBRE_TARGET QMapLibre::QMapLibre)
endif()

if(QMapLibre_FOUND AND QMAPLIBRE_TARGET)
    set(HAS_QMAPLIBRE TRUE)
    message(STATUS "QMapLibre found - map rendering enabled (target: ${QMAPLIBRE_TARGET})")
else()
    set(HAS_QMAPLIBRE FALSE)
    message(STATUS "QMapLibre not found - map rendering disabled (placeholder will be shown)")
    if(SCOOTUI_ALLOW_MISSING_QMAPLIBRE)
        message(WARNING "SCOOTUI_ALLOW_MISSING_QMAPLIBRE is set and QMapLibre is absent. "
                        "This is a reduced build with no map rendering - not equivalent to a device build.")
    endif()
endif()

if(DESKTOP_MODE)
    add_definitions(-DDESKTOP_MODE)
    message(STATUS "Desktop mode enabled - simulator panel available")
endif()

qt_standard_project_setup(REQUIRES 6.4)

set(CPP_SOURCES
    src/main.cpp
    src/core/EnvConfig.cpp
    src/core/DataPartition.cpp
    src/core/HmiLatencyMonitor.cpp
    src/core/Application.cpp
    src/core/BootGate.cpp
    src/core/BootHandover.cpp
    src/core/BootTransition.cpp
    src/core/BootWipe.cpp
    src/core/ShortcutMenuItems.cpp
    src/services/DestinationRpc.cpp
    src/services/RideGroupJson.cpp
    src/services/RideGroupJournal.cpp
    src/services/RideGroupService.cpp
    src/repositories/InMemoryMdbRepository.cpp
    src/repositories/RedisMdbRepository.cpp
    src/repositories/HiredisWorker.cpp
    src/repositories/PubsubWorker.cpp
    src/repositories/BootPrefetch.cpp
    src/stores/SyncableStore.cpp
    src/stores/EngineStore.cpp
    src/stores/VehicleStore.cpp
    src/models/EnumStrings.cpp
    src/stores/BatteryStore.cpp
    src/stores/GpsStore.cpp
    src/stores/MotionStore.cpp
    src/stores/BluetoothStore.cpp
    src/stores/InternetStore.cpp
    src/stores/ModemStore.cpp
    src/stores/NavigationStore.cpp
    src/stores/SettingsStore.cpp
    src/stores/OtaStore.cpp
    src/stores/UsbStore.cpp
    src/stores/UmsLogStore.cpp
    src/stores/SpeedLimitStore.cpp
    src/stores/AutoStandbyStore.cpp
    src/stores/ScooterStore.cpp
    src/stores/CbBatteryStore.cpp
    src/stores/AuxBatteryStore.cpp
    src/stores/ThemeStore.cpp
    src/stores/ScreenStore.cpp
    src/stores/MenuStore.cpp
    src/stores/HopOnStore.cpp
    src/stores/KeycardStore.cpp
    src/stores/TripStore.cpp
    src/stores/ShutdownStore.cpp
    src/stores/LocaleStore.cpp
    src/stores/ShortcutMenuStore.cpp
    src/stores/ConnectionStore.cpp
    src/stores/DashboardStore.cpp
    src/stores/SavedLocationsStore.cpp
    src/stores/RecentDestinationsStore.cpp
    src/services/SettingsService.cpp
    src/services/BootThemeService.cpp
    src/services/AutoThemeService.cpp
    src/services/GestureSynth.cpp
    src/services/InputHandler.cpp
    src/services/NavigationService.cpp
    src/services/RoutePlanRpc.cpp
    src/services/TripHistoryService.cpp
    src/services/DoctorService.cpp
    src/services/ToastService.cpp
    src/services/AttentionPolicy.cpp
    src/services/NotificationService.cpp
    src/services/NotificationIngress.cpp
    src/services/SoundCueService.cpp
    src/services/SoundCuePlayer.cpp
    src/services/SoundCuePlayer.h
    src/services/MapService.cpp
    src/services/MapPlanGeometry.cpp
    src/services/MapStyleComposer.cpp
    src/services/MapStyleComposer.h
    src/services/MapStyleMetadata.cpp
    src/services/LowTemperatureMonitor.cpp
    src/services/LowSocMonitor.cpp
    src/services/OtaMonitor.cpp
    src/services/BluetoothHealthMonitor.cpp
    src/services/HandlebarLockMonitor.cpp
    src/services/BackupBatteryMonitor.cpp
    src/services/ChargingSystemMonitor.cpp
    src/services/NavigationAvailabilityService.cpp
    src/services/SavedLocationsService.cpp
    src/services/RecentDestinationsService.cpp
    src/services/RoutePlanService.cpp
    src/services/ReverseGeocodingService.cpp
    src/services/SerialNumberService.cpp
    src/services/AddressDatabaseService.cpp
    src/services/FlatTrie.cpp
    src/services/SystemInfoService.cpp
    src/services/VectorTileDecoder.cpp
    src/services/MapDownloadService.cpp
    src/services/UpdateChannelService.cpp
    src/services/CloudPairingService.cpp
    src/services/PairingQrItem.cpp
    third_party/qrcodegen/qrcodegen.cpp
    src/services/RoadMatcher.cpp
    src/services/StreetQueryDispatcher.cpp
    src/services/StreetQueryDispatcher.h
    src/services/StreetQuery.cpp
    src/services/RoadMatchDispatcher.cpp
    src/services/RoadWorkerThreads.cpp
    src/services/RoadInfoService.cpp
    src/services/TileLoader.cpp
    src/services/OdometerMilestoneService.cpp
    src/routing/ValhallaClient.cpp
    src/l10n/Translations.cpp
    src/utils/FaultFormatter.cpp
    src/utils/ZstdDecompressor.cpp
    src/stores/FaultEventStore.cpp
    src/stores/SmsStore.cpp
    src/stores/FaultsStore.cpp
)

set(CPP_HEADERS
    src/core/AppConfig.h
    src/core/ShortcutMenuItems.h
    src/services/DestinationRpc.h
    src/services/RideGroupJson.h
    src/services/RideGroupJournal.h
    src/services/RideGroupService.h
    src/core/EnvConfig.h
    src/core/DataPartition.h
    src/core/HmiLatencyMonitor.h
    src/core/HmiLatencyMetrics.h
    src/core/Application.h
    src/core/BootGate.h
    src/core/BootHandover.h
    src/core/BootTransition.h
    src/core/BootWipe.h
    src/models/Enums.h
    src/models/EnumStrings.h
    src/models/MenuNode.h
    src/models/SavedLocation.h
    src/repositories/MdbRepository.h
    src/repositories/InMemoryMdbRepository.h
    src/repositories/RedisMdbRepository.h
    src/repositories/HiredisAdapter.h
    src/repositories/HiredisWorker.h
    src/repositories/PubsubWorker.h
    src/repositories/BootChannels.h
    src/repositories/BootPrefetch.h
    src/stores/SyncableStore.h
    src/stores/EngineStore.h
    src/stores/VehicleStore.h
    src/stores/BatteryStore.h
    src/stores/GpsStore.h
    src/stores/MotionStore.h
    src/stores/BluetoothStore.h
    src/stores/InternetStore.h
    src/stores/ModemStore.h
    src/stores/NavigationStore.h
    src/stores/SettingsStore.h
    src/stores/OtaStore.h
    src/stores/UsbStore.h
    src/stores/UmsLogStore.h
    src/stores/SpeedLimitStore.h
    src/stores/SpeedLimitParser.h
    src/stores/RoadSignStyle.h
    src/stores/AutoStandbyStore.h
    src/stores/CbBatteryStore.h
    src/stores/AuxBatteryStore.h
    src/stores/ThemeStore.h
    src/stores/ScreenStore.h
    src/stores/MenuStore.h
    src/stores/KeycardStore.h
    src/stores/TripStore.h
    src/stores/ShutdownStore.h
    src/stores/LocaleStore.h
    src/stores/ShortcutMenuStore.h
    src/stores/ConnectionStore.h
    src/stores/DashboardStore.h
    src/stores/SavedLocationsStore.h
    src/services/SettingsService.h
    src/services/BootThemeService.h
    src/services/AutoThemeService.h
    src/services/GestureSynth.h
    src/services/InputHandler.h
    src/services/NavigationService.h
    src/services/ToastService.h
    src/services/AttentionPolicy.h
    src/services/NotificationService.h
    src/services/NotificationIngress.h
    src/services/SoundCueService.h
    src/services/MapService.h
    src/services/MapStyleMetadata.h
    src/services/MapCameraPolicy.h
    src/services/NavigationCadence.h
    src/services/LowTemperatureMonitor.h
    src/services/LowSocMonitor.h
    src/services/OtaMonitor.h
    src/services/BluetoothHealthMonitor.h
    src/services/HandlebarLockMonitor.h
    src/services/BackupBatteryMonitor.h
    src/services/ChargingSystemMonitor.h
    src/services/NavigationAvailabilityService.h
    src/services/SavedLocationsService.h
    src/services/ReverseGeocodingService.h
    src/services/SerialNumberService.h
    src/services/AddressDatabaseService.h
    src/services/FlatTrie.h
    src/services/SystemInfoService.h
    src/services/TripHistoryService.h
    src/services/DoctorService.h
    src/services/UpdateChannelService.h
    src/services/CloudPairingService.h
    src/services/PairingQrItem.h
    src/services/VectorTileDecoder.h
    src/services/MapDownloadService.h
    src/services/RoadMatcher.h
    src/services/RoadMatchDispatcher.h
    src/services/RoadWorkerThreads.h
    src/services/RoadInfoService.h
    src/services/TileLoader.h
    src/services/RoadMatchPolicy.h
    src/services/OdometerMilestoneService.h
    src/models/MapMetadata.h
    src/routing/RouteModels.h
    src/routing/RouteHelpers.h
    src/routing/ValhallaClient.h
    src/l10n/Translations.h
    src/utils/FaultFormatter.h
    src/utils/ZstdDecompressor.h
    src/utils/FileOps.h
    src/utils/HDiffPatcher.h
    src/utils/MapDeltaPatcher.h
    src/stores/FaultEventStore.h
    src/stores/SmsStore.h
    src/stores/FaultsStore.h
)

# Simulator sources (always compiled, only activated at runtime in sim mode)
list(APPEND CPP_SOURCES src/simulator/SimulatorService.cpp)
list(APPEND CPP_HEADERS src/simulator/SimulatorService.h)

qt_add_executable(scootui ${CPP_SOURCES} ${CPP_HEADERS})

set_target_properties(scootui PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

set(QML_FILES
    qml/Main.qml
    qml/screens/ClusterScreen.qml
    qml/screens/MaintenanceScreen.qml
    qml/screens/AboutScreen.qml
    qml/screens/DebugScreen.qml
    qml/screens/MotionDebugScreen.qml
    qml/screens/MapScreen.qml
    qml/screens/AddressSelectionScreen.qml
    qml/screens/NavigationSetupScreen.qml
    qml/screens/FaultsScreen.qml
    qml/screens/SmsInboxScreen.qml
    qml/screens/TripHistoryScreen.qml
    qml/screens/DoctorScreen.qml
    qml/screens/TripHistoryMap.qml
    qml/screens/TripHistoryMapLegacy.qml
    qml/screens/CloudPairingScreen.qml
    qml/screens/SystemInfoScreen.qml
    qml/screens/UpdateModeInfoScreen.qml
    qml/screens/UpdateChannelScreen.qml
    qml/screens/HopOnInfoScreen.qml
    qml/screens/KeycardEnrollInfoScreen.qml
    qml/widgets/navigation/TurnByTurnWidget.qml
    qml/widgets/navigation/NavigationStatusOverlay.qml
    qml/widgets/navigation/RoundaboutIcon.qml
    qml/widgets/navigation/RoundaboutIconFromMap.qml
    qml/widgets/speedometer/SpeedometerDisplay.qml
    qml/widgets/speedometer/HyperspaceStreaks.qml
    qml/widgets/status_bars/TopStatusBar.qml
    qml/widgets/status_bars/ClockDisplay.qml
    qml/widgets/status_bars/BatteryDisplay.qml
    qml/widgets/status_bars/BatteryIcon.qml
    qml/widgets/status_bars/UnifiedBottomStatusBar.qml
    qml/widgets/status_bars/SpeedCenterWidget.qml
    qml/widgets/cluster/BlinkerRow.qml
    qml/widgets/cluster/ClusterBottomBar.qml
    qml/widgets/power/PowerDisplay.qml
    qml/widgets/indicators/IndicatorLight.qml
    qml/widgets/indicators/IndicatorLights.qml
    qml/widgets/indicators/StatusIndicators.qml
    qml/widgets/indicators/TelltalePanel.qml
    qml/widgets/indicators/SpeedLimitIndicator.qml
    qml/widgets/indicators/CalendarDayIcon.qml
    qml/widgets/indicators/RoadNameDisplay.qml
    qml/widgets/indicators/RoadInfoRow.qml
    qml/widgets/blinker/BlinkerOverlay.qml
    qml/widgets/shutdown/ShutdownOverlay.qml
    qml/widgets/components/SvgIcon.qml
    qml/widgets/components/OtaStatusIcon.qml
    qml/widgets/components/ControlHints.qml
    qml/widgets/components/CountdownBar.qml
    qml/widgets/components/MaterialIcon.qml
    qml/widgets/components/TintedImage.qml
    qml/widgets/components/OverflowChip.qml
    qml/widgets/components/FrostedGlass.qml
    qml/widgets/components/MilestoneConfettiLayer.qml
    qml/widgets/components/BalancedText.qml
    qml/widgets/map/MapViewWidget.qml
    qml/widgets/map/MapViewContent.qml
    qml/widgets/map/MapViewContentLegacy.qml
    qml/widgets/map/VehicleMarker.qml
    qml/widgets/map/NorthIndicator.qml
    qml/widgets/map/ScaleBar.qml
    qml/overlays/MenuOverlay.qml
    qml/overlays/MenuItem.qml
    qml/overlays/ShortcutMenuOverlay.qml
    qml/overlays/UmsOverlay.qml
    qml/overlays/BluetoothPinCodeOverlay.qml
    qml/overlays/ManualHibernationOverlay.qml
    qml/overlays/AutoLockCountdownOverlay.qml
    qml/overlays/HopOnLearnOverlay.qml
    qml/overlays/HopOnLockOverlay.qml
    qml/overlays/VersionOverlay.qml
    qml/overlays/ToastOverlay.qml
    qml/overlays/OdometerMilestoneOverlay.qml
    qml/overlays/MilestoneCelebrationOverlay.qml
    qml/overlays/DebugOverlay.qml
    qml/overlays/ServiceModeOverlay.qml
    qml/overlays/BootWipeOverlay.qml
    qml/simulator/SimulatorWindow.qml
    qml/notifications/QueuedNotificationCounts.qml
    qml/notifications/NotificationCard.qml
    qml/notifications/UnifiedAttentionDock.qml
)

set_source_files_properties(
    qml/widgets/components/MaterialIcon.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

set(SOUND_CUE_FILES
    assets/sounds/battery-inserted.wav
    assets/sounds/battery-removed.wav
    assets/sounds/seatbox-open.wav
    assets/sounds/seatbox-closed.wav
    assets/sounds/scooter-unlock.wav
    assets/sounds/vehicle-ready-to-drive.wav
    assets/sounds/vehicle-ready-to-drive-to-parked.wav
    assets/sounds/scooter-lock.wav
    assets/sounds/blinker-pulse.wav
    assets/sounds/blinker-off.wav
    assets/sounds/toast-info.wav
    assets/sounds/toast-success.wav
    assets/sounds/toast-warning.wav
    assets/sounds/toast-error.wav
    assets/sounds/nav-start.wav
    assets/sounds/nav-hop.wav
    assets/sounds/nav-arrive.wav
    assets/sounds/nav-stop.wav
)

qt_add_qml_module(scootui
    URI ScootUI
    RESOURCE_PREFIX "/"
    VERSION 1.0
    QML_FILES ${QML_FILES}
    RESOURCES
        qml/widgets/components/qmldir
        qml/screens/MapDownloadPolicy.js
        qml/screens/SimStatus.js
        assets/icons/librescoot-turn-left.svg
        assets/icons/librescoot-turn-right.svg
        assets/icons/librescoot-keep-left.svg
        assets/icons/librescoot-keep-left-light.svg
        assets/icons/librescoot-keep-right.svg
        assets/icons/librescoot-keep-right-light.svg
        assets/icons/librescoot-hazards.svg
        assets/icons/librescoot-engine-warning.svg
        assets/icons/librescoot-parking-brake.svg
        assets/icons/librescoot-seatbox-open.svg
        assets/icons/librescoot-brake-left.svg
        assets/icons/librescoot-brake-right.svg
        assets/icons/librescoot-horn.svg
        assets/icons/librescoot-seatbox-button.svg
        assets/icons/librescoot-turtle-mode.svg
        assets/icons/librescoot-propulsion-battery-fault.svg
        assets/icons/librescoot-main-battery-blank.svg
        assets/icons/librescoot-main-battery-empty.svg
        assets/icons/librescoot-main-battery-absent.svg
        assets/icons/librescoot-main-battery-asleep.svg
        assets/icons/librescoot-main-battery-asleep-mask.svg
        assets/icons/librescoot-main-battery-asleep-overlay.svg
        assets/icons/librescoot-main-battery-fault.svg
        assets/icons/librescoot-main-battery-locked.svg
        assets/icons/librescoot-cb-battery-blank.svg
        assets/icons/librescoot-cb-battery-level-0.svg
        assets/icons/librescoot-cb-battery-level-25.svg
        assets/icons/librescoot-cb-battery-level-50.svg
        assets/icons/librescoot-cb-battery-level-75.svg
        assets/icons/librescoot-cb-battery-level-100.svg
        assets/icons/librescoot-aux-battery-blank.svg
        assets/icons/librescoot-aux-battery-level-0.svg
        assets/icons/librescoot-aux-battery-level-25.svg
        assets/icons/librescoot-aux-battery-level-50.svg
        assets/icons/librescoot-aux-battery-level-75.svg
        assets/icons/librescoot-aux-battery-level-100.svg
        assets/icons/librescoot-battery-charging-condition.svg
        assets/icons/librescoot-overlay-error.svg
        assets/icons/librescoot-overlay-error-light.svg
        assets/icons/librescoot-overlay-locked.svg
        assets/icons/librescoot-overlay-slashed.svg
        assets/icons/librescoot-overlay-slashed-light.svg
        assets/icons/librescoot-overlay-charging.svg
        assets/icons/librescoot-overlay-asleep.svg
        assets/icons/librescoot-overlay-idle.svg
        assets/icons/librescoot-overlay-idle-light.svg
        assets/icons/librescoot-bluetooth-connected.svg
        assets/icons/librescoot-bluetooth-disconnected.svg
        assets/icons/librescoot-bluetooth-error.svg
        assets/icons/librescoot-gps-off.svg
        assets/icons/librescoot-gps-searching.svg
        assets/icons/librescoot-gps-center-dot.svg
        assets/icons/librescoot-gps-fix-established.svg
        assets/icons/librescoot-gps-error.svg
        assets/icons/librescoot-internet-cloud-connected.svg
        assets/icons/librescoot-internet-cloud-disconnected.svg
        assets/icons/librescoot-internet-modem-off.svg
        assets/icons/librescoot-internet-modem-disconnected.svg
        assets/icons/librescoot-internet-modem-connected-0.svg
        assets/icons/librescoot-internet-modem-connected-1.svg
        assets/icons/librescoot-internet-modem-connected-2.svg
        assets/icons/librescoot-internet-modem-connected-3.svg
        assets/icons/librescoot-internet-modem-connected-4.svg
        assets/icons/librescoot-ota-status-downloading.svg
        assets/icons/librescoot-ota-status-preparing.svg
        assets/icons/librescoot-ota-status-installing.svg
        assets/icons/librescoot-ota-status-waiting-for-reboot.svg
        assets/icons/librescoot-ota-status-error.svg
        assets/icons/speedlimit_none.svg
        assets/icons/speedlimit_unknown.svg
        assets/icons/speedlimit_blank.svg
        assets/icons/calendar_blank.svg
        assets/icons/librescoot-logo.png
        assets/icons/librescoot-logotype.svg
        assets/icons/librescoot-logo-small.png
        assets/icons/nav-setup-qr.png
        assets/icons/ums-docs-qr.png
        ${SOUND_CUE_FILES}
        assets/routes/route1.json
        assets/routes/route2.json
        assets/routes/route3.json
        assets/routes/route4.json
        assets/routes/route5.json
        assets/routes/route6.json
        assets/routes/route7.json
        assets/routes/route1_de.json
        assets/routes/route2_de.json
        assets/routes/route3_de.json
        assets/routes/route4_de.json
        assets/routes/route5_de.json
        assets/routes/route6_de.json
        # Subsetted copies; see scripts/subset-fonts.sh and the originals in
        # assets/fonts/ if you need to regenerate after a font update.
        assets/fonts/subset/Roboto-Regular.ttf
        assets/fonts/subset/Roboto-Bold.ttf
        assets/fonts/subset/Roboto-Medium.ttf
        assets/fonts/subset/Roboto-Light.ttf
        assets/fonts/subset/RobotoCondensed-Bold.ttf
        assets/fonts/subset/RobotoCondensed-Regular.ttf
        assets/fonts/subset/MaterialSymbolsOutlined-Filled.ttf
        assets/fonts/subset/ScootUISymbols.ttf
        assets/styles/mapdark.json
        assets/styles/maplight.json
)

target_include_directories(scootui PRIVATE ${HIREDIS_INCLUDE_DIRS})
target_link_directories(scootui PRIVATE ${HIREDIS_LIBRARY_DIRS})

target_link_libraries(scootui PRIVATE
    Qt6::Quick
    Qt6::Svg
    Qt6::Network
    Qt6::Sql
    Qt6::Concurrent
    Qt6::Multimedia
    ZLIB::ZLIB
    ${HIREDIS_LIBRARIES}
    ${ZSTD_LIBRARIES}
)

# The map is rendered by the MapLibre QML plugin, which loads libQMapLibre
# itself. Nothing in the C++ tree uses it, so it is not linked here: as a
# NEEDED library it would be mapped and relocated on every exec, including
# boots that never show the map.

if(DESKTOP_MODE)
    target_link_libraries(scootui PRIVATE Qt6::QuickControls2)
endif()

target_include_directories(scootui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/third_party/qrcodegen)
target_include_directories(scootui PRIVATE ${ZSTD_INCLUDE_DIRS})
target_link_directories(scootui PRIVATE ${ZSTD_LIBRARY_DIRS})

install(TARGETS scootui
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(BUILD_TESTING)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
    qt_add_executable(ride_group_journal_test tests/RideGroupJournalTest.cpp
        src/services/RideGroupJson.cpp src/services/RideGroupJournal.cpp)
    target_include_directories(ride_group_journal_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ride_group_journal_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME ride_group_journal_test COMMAND ride_group_journal_test)
    qt_add_executable(ride_group_ipc_writer_test tests/RideGroupIpcWriterTest.cpp
        src/repositories/HiredisWorker.cpp src/repositories/HiredisWorker.h)
    target_include_directories(ride_group_ipc_writer_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${HIREDIS_INCLUDE_DIRS})
    target_link_directories(ride_group_ipc_writer_test PRIVATE ${HIREDIS_LIBRARY_DIRS})
    target_link_libraries(ride_group_ipc_writer_test PRIVATE Qt6::Core Qt6::Test ${HIREDIS_LIBRARIES})
    add_test(NAME ride_group_ipc_writer_test COMMAND ride_group_ipc_writer_test)
    qt_add_executable(ride_group_service_test tests/RideGroupServiceTest.cpp
        src/services/RideGroupJson.cpp src/services/RideGroupJournal.cpp src/services/RideGroupService.cpp
        src/services/RideGroupService.h src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp src/repositories/InMemoryMdbRepository.h)
    target_include_directories(ride_group_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ride_group_service_test PRIVATE Qt6::Core Qt6::Gui Qt6::Concurrent Qt6::Test)
    add_test(NAME ride_group_service_test COMMAND ride_group_service_test)
    qt_add_executable(ride_group_map_render_test tests/RideGroupMapRenderTest.cpp
        src/services/RideGroupJson.cpp src/services/RideGroupJournal.cpp src/services/RideGroupService.cpp
        src/services/RideGroupService.h src/services/MapStyleComposer.cpp src/services/MapStyleMetadata.cpp
        src/repositories/MdbRepository.h src/repositories/InMemoryMdbRepository.cpp src/repositories/InMemoryMdbRepository.h)
    target_include_directories(ride_group_map_render_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ride_group_map_render_test PRIVATE Qt6::Quick Qt6::Concurrent Qt6::Test)
    if(HAS_QMAPLIBRE)
        add_test(NAME ride_group_map_render_test COMMAND ride_group_map_render_test)
        set_tests_properties(ride_group_map_render_test PROPERTIES LABELS "map-render" TIMEOUT 30)
    endif()

    set(APPLICATION_NOTIFICATION_TEST_SOURCES ${CPP_SOURCES})
    list(REMOVE_ITEM APPLICATION_NOTIFICATION_TEST_SOURCES src/main.cpp)
    qt_add_executable(application_notification_test
        tests/ApplicationNotificationTest.cpp
        ${APPLICATION_NOTIFICATION_TEST_SOURCES} ${CPP_HEADERS})
    target_include_directories(application_notification_test PRIVATE
        $<TARGET_PROPERTY:scootui,INCLUDE_DIRECTORIES>)
    target_link_directories(application_notification_test PRIVATE
        $<TARGET_PROPERTY:scootui,LINK_DIRECTORIES>)
    target_link_libraries(application_notification_test PRIVATE
        $<GENEX_EVAL:$<TARGET_PROPERTY:scootui,LINK_LIBRARIES>> Qt6::Test)
    file(GLOB APPLICATION_TEST_ICONS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/*.svg")
    file(GLOB APPLICATION_TEST_FONTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/subset/*")
    qt_add_resources(application_notification_test "application_notification_assets"
        PREFIX "/ScootUI" BASE "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES ${QML_FILES} qml/widgets/components/qmldir qml/screens/SimStatus.js
              ${APPLICATION_TEST_ICONS} ${APPLICATION_TEST_FONTS} ${SOUND_CUE_FILES}
              assets/styles/mapdark.json assets/styles/maplight.json)
    add_test(NAME application_notification_test COMMAND application_notification_test)
    set_tests_properties(application_notification_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
        TIMEOUT 60)

    qt_add_executable(doctor_service_test tests/DoctorServiceTest.cpp
        src/services/DoctorService.cpp src/services/DoctorService.h)
    target_include_directories(doctor_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(doctor_service_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME doctor_service_test COMMAND doctor_service_test)

    qt_add_executable(cloud_pairing_service_test tests/CloudPairingServiceTest.cpp
        src/services/CloudPairingService.cpp src/services/CloudPairingService.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp src/repositories/InMemoryMdbRepository.h)
    target_include_directories(cloud_pairing_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(cloud_pairing_service_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME cloud_pairing_service_test COMMAND cloud_pairing_service_test)

    qt_add_executable(cloud_pairing_screen_test tests/CloudPairingScreenTest.cpp
        src/services/PairingQrItem.cpp src/services/PairingQrItem.h third_party/qrcodegen/qrcodegen.cpp
        src/services/CloudPairingService.cpp src/services/CloudPairingService.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp src/repositories/InMemoryMdbRepository.h
        src/l10n/Translations.cpp src/l10n/Translations.h)
    target_include_directories(cloud_pairing_screen_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/third_party/qrcodegen)
    target_link_libraries(cloud_pairing_screen_test PRIVATE Qt6::Quick Qt6::Svg Qt6::Test)
    add_test(NAME cloud_pairing_screen_test COMMAND cloud_pairing_screen_test)
    set_tests_properties(cloud_pairing_screen_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

    qt_add_executable(sms_inbox_screen_test tests/SmsInboxScreenTest.cpp
        src/l10n/Translations.cpp src/l10n/Translations.h)
    target_include_directories(sms_inbox_screen_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(sms_inbox_screen_test PRIVATE Qt6::Quick Qt6::Test)
    add_test(NAME sms_inbox_screen_test COMMAND sms_inbox_screen_test)
    set_tests_properties(sms_inbox_screen_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

    qt_add_executable(sms_store_test
        tests/SmsStoreTest.cpp
        src/repositories/MdbRepository.h
        src/stores/SmsStore.cpp src/stores/SmsStore.h
        src/stores/SyncableStore.cpp src/stores/SyncableStore.h
        src/repositories/InMemoryMdbRepository.cpp src/repositories/InMemoryMdbRepository.h)
    target_include_directories(sms_store_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(sms_store_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME sms_store_test COMMAND sms_store_test)

    qt_add_executable(gps_store_test
        tests/GpsStoreTest.cpp
        src/repositories/MdbRepository.h
        src/stores/GpsStore.cpp
        src/stores/GpsStore.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
    )
    target_include_directories(gps_store_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(gps_store_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME gps_store_test COMMAND gps_store_test)

    qt_add_executable(settings_store_color_test
        tests/SettingsStoreColorTest.cpp
        src/stores/SettingsStore.cpp
        src/stores/SettingsStore.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/models/Enums.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
    )
    target_include_directories(settings_store_color_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(settings_store_color_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME settings_store_color_test COMMAND settings_store_color_test)

    qt_add_executable(screen_store_test
        tests/ScreenStoreTest.cpp
        src/stores/ScreenStore.cpp
        src/stores/ScreenStore.h
        src/stores/SettingsStore.cpp
        src/stores/SettingsStore.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/models/Enums.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
    )
    target_include_directories(screen_store_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(screen_store_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME screen_store_test COMMAND screen_store_test)

    qt_add_executable(boot_theme_service_test
        tests/BootThemeServiceTest.cpp
        src/services/BootThemeService.cpp
        src/services/BootThemeService.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
    )
    target_include_directories(boot_theme_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(boot_theme_service_test PRIVATE Qt6::Core Qt6::Multimedia Qt6::Test)
    add_test(NAME boot_theme_service_test COMMAND boot_theme_service_test)
    set_tests_properties(boot_theme_service_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    qt_add_executable(auto_theme_service_test
        tests/AutoThemeServiceTest.cpp
        src/services/AutoThemeService.cpp
        src/services/AutoThemeService.h
        src/stores/ThemeStore.cpp
        src/stores/ThemeStore.h
        src/stores/SettingsStore.cpp
        src/stores/SettingsStore.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
    )
    target_include_directories(auto_theme_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(auto_theme_service_test PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
    add_test(NAME auto_theme_service_test COMMAND auto_theme_service_test)

    qt_add_executable(keycard_store_test
        tests/KeycardStoreTest.cpp
        src/stores/KeycardStore.cpp
        src/stores/KeycardStore.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
    )
    target_include_directories(keycard_store_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(keycard_store_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME keycard_store_test COMMAND keycard_store_test)

    qt_add_executable(map_style_metadata_test
        tests/MapStyleMetadataTest.cpp
        src/services/MapStyleMetadata.cpp
        src/services/MapStyleMetadata.h
    )
    target_include_directories(map_style_metadata_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(map_style_metadata_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME map_style_metadata_test COMMAND map_style_metadata_test)

    qt_add_executable(map_style_composer_test
        tests/MapStyleComposerTest.cpp
        src/services/MapStyleComposer.cpp
        src/services/MapStyleComposer.h
        src/services/MapStyleMetadata.h
    )
    target_include_directories(map_style_composer_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(map_style_composer_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME map_style_composer_test COMMAND map_style_composer_test)

    qt_add_executable(shortcut_menu_store_test
        tests/ShortcutMenuStoreTest.cpp
        src/stores/ShortcutMenuStore.cpp
        src/stores/EngineStore.cpp
        src/stores/EngineStore.h
        src/stores/VehicleStore.cpp
        src/stores/ScreenStore.cpp
        src/stores/SettingsStore.cpp
        src/stores/SyncableStore.cpp
        src/services/SettingsService.cpp
        src/core/ShortcutMenuItems.cpp
        src/models/Enums.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
    )
    target_include_directories(shortcut_menu_store_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(shortcut_menu_store_test PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Test)
    add_test(NAME shortcut_menu_store_test COMMAND shortcut_menu_store_test)

    qt_add_executable(saved_locations_service_test
        tests/SavedLocationsServiceTest.cpp
        src/services/SavedLocationsService.cpp
        src/services/SavedLocationsService.h
        src/services/DestinationRpc.cpp
        src/services/DestinationRpc.h
        src/core/ShortcutMenuItems.cpp
        src/models/SavedLocation.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
    )
    target_include_directories(saved_locations_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(saved_locations_service_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME saved_locations_service_test COMMAND saved_locations_service_test)

    qt_add_executable(position_estimator_test
        tests/PositionEstimatorTest.cpp
        src/services/PositionEstimator.h
    )
    target_include_directories(position_estimator_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(position_estimator_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME position_estimator_test COMMAND position_estimator_test)

    qt_add_executable(reroute_policy_test
        tests/ReroutePolicyTest.cpp
        src/routing/ReroutePolicy.h
        src/routing/RouteModels.h
    )
    target_include_directories(reroute_policy_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(reroute_policy_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME reroute_policy_test COMMAND reroute_policy_test)

    qt_add_executable(road_match_policy_test
        tests/RoadMatchPolicyTest.cpp
        src/services/RoadMatchPolicy.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/stores/SpeedLimitStore.cpp
        src/stores/SpeedLimitStore.h
        src/stores/SpeedLimitParser.h
        src/stores/RoadSignStyle.h
    )
    target_include_directories(road_match_policy_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(road_match_policy_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME road_match_policy_test COMMAND road_match_policy_test)

    qt_add_executable(road_info_service_test
        tests/RoadInfoServiceTest.cpp
        src/services/RoadInfoService.cpp
        src/services/StreetQueryDispatcher.cpp
        src/services/StreetQuery.cpp
        src/services/RoadMatchDispatcher.cpp
        src/services/RoadMatcher.cpp
        src/services/RoadWorkerThreads.cpp
        src/services/TileLoader.cpp
        src/services/VectorTileDecoder.cpp
        src/services/NavigationService.cpp
        src/services/RoutePlanRpc.cpp
        src/services/RoutePlanService.cpp
        src/services/MapService.cpp
        src/services/MapPlanGeometry.cpp
        src/services/MapStyleComposer.cpp
        src/services/MapStyleMetadata.cpp
        src/routing/ValhallaClient.cpp
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/stores/SyncableStore.cpp
        src/stores/SpeedLimitStore.cpp
        src/stores/GpsStore.cpp
        src/stores/NavigationStore.cpp
        src/stores/VehicleStore.cpp
        src/stores/SettingsStore.cpp
        src/stores/ThemeStore.cpp
        src/stores/MotionStore.cpp
        src/stores/EngineStore.cpp
    )
    target_include_directories(road_info_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(road_info_service_test PRIVATE SCOOTUI_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(road_info_service_test PRIVATE Qt6::Quick Qt6::Core Qt6::Gui Qt6::Network Qt6::Sql Qt6::Test ZLIB::ZLIB)
    add_test(NAME road_info_service_test COMMAND road_info_service_test)
    set_tests_properties(road_info_service_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

    qt_add_executable(navigation_hop_test
        tests/NavigationHopTest.cpp
        src/services/RoadInfoService.cpp
        src/services/StreetQueryDispatcher.cpp
        src/services/StreetQuery.cpp
        src/services/RoadMatchDispatcher.cpp
        src/services/RoadMatcher.cpp
        src/services/RoadWorkerThreads.cpp
        src/services/TileLoader.cpp
        src/services/VectorTileDecoder.cpp
        src/services/NavigationService.cpp
        src/services/RoutePlanRpc.cpp
        src/services/RoutePlanService.cpp
        src/services/MapService.cpp
        src/services/MapPlanGeometry.cpp
        src/services/MapStyleComposer.cpp
        src/services/MapStyleMetadata.cpp
        src/routing/ValhallaClient.cpp
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/stores/SyncableStore.cpp
        src/stores/SpeedLimitStore.cpp
        src/stores/GpsStore.cpp
        src/stores/NavigationStore.cpp
        src/stores/VehicleStore.cpp
        src/stores/SettingsStore.cpp
        src/stores/ThemeStore.cpp
        src/stores/MotionStore.cpp
        src/stores/EngineStore.cpp
    )
    target_include_directories(navigation_hop_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(navigation_hop_test PRIVATE SCOOTUI_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(navigation_hop_test PRIVATE Qt6::Quick Qt6::Core Qt6::Gui Qt6::Network Qt6::Sql Qt6::Test ZLIB::ZLIB)
    add_test(NAME navigation_hop_test COMMAND navigation_hop_test)
    set_tests_properties(navigation_hop_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 90)

    qt_add_executable(map_timing_test
        tests/MapTimingTest.cpp
        src/services/MapCameraPolicy.h
        src/services/NavigationCadence.h
        src/routing/RouteModels.h
    )
    target_include_directories(map_timing_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(map_timing_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME map_timing_test COMMAND map_timing_test)

    qt_add_executable(data_partition_test
        tests/DataPartitionTest.cpp
        src/core/DataPartition.cpp
        src/core/DataPartition.h
    )
    target_include_directories(data_partition_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(data_partition_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME data_partition_test COMMAND data_partition_test)

    qt_add_executable(tile_loader_test
        tests/TileLoaderTest.cpp
        src/services/StreetQuery.cpp
        src/services/TileLoader.cpp
        src/services/TileLoader.h
        src/services/VectorTileDecoder.cpp
        src/services/VectorTileDecoder.h
    )
    target_include_directories(tile_loader_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(tile_loader_test PRIVATE Qt6::Core Qt6::Sql Qt6::Test ZLIB::ZLIB)
    add_test(NAME tile_loader_test COMMAND tile_loader_test)

    qt_add_executable(regional_map_catalog_test tests/RegionalMapCatalogTest.cpp)
    target_include_directories(regional_map_catalog_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(regional_map_catalog_test PRIVATE Qt6::Core Qt6::Sql Qt6::Test)
    add_test(NAME regional_map_catalog_test COMMAND regional_map_catalog_test)

    qt_add_executable(boot_channels_test
        tests/BootChannelsTest.cpp
        src/repositories/BootChannels.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/stores/AutoStandbyStore.cpp
        src/stores/AutoStandbyStore.h
        src/stores/AuxBatteryStore.cpp
        src/stores/AuxBatteryStore.h
        src/stores/BatteryStore.cpp
        src/stores/BatteryStore.h
        src/stores/BluetoothStore.cpp
        src/stores/BluetoothStore.h
        src/stores/CbBatteryStore.cpp
        src/stores/CbBatteryStore.h
        src/stores/DashboardStore.cpp
        src/stores/DashboardStore.h
        src/stores/EngineStore.cpp
        src/stores/EngineStore.h
        src/stores/GpsStore.cpp
        src/stores/GpsStore.h
        src/stores/InternetStore.cpp
        src/stores/InternetStore.h
        src/stores/ModemStore.cpp
        src/stores/ModemStore.h
        src/stores/MotionStore.cpp
        src/stores/MotionStore.h
        src/stores/NavigationStore.cpp
        src/stores/NavigationStore.h
        src/stores/OtaStore.cpp
        src/stores/OtaStore.h
        src/stores/ScooterStore.cpp
        src/stores/ScooterStore.h
        src/stores/SettingsStore.cpp
        src/stores/SettingsStore.h
        src/stores/SpeedLimitStore.cpp
        src/stores/SpeedLimitStore.h
        src/stores/UsbStore.cpp
        src/stores/UsbStore.h
        src/stores/VehicleStore.cpp
        src/stores/VehicleStore.h
    )
    target_include_directories(boot_channels_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(boot_channels_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME boot_channels_test COMMAND boot_channels_test)

    qt_add_executable(street_query_dispatcher_test
        tests/StreetQueryDispatcherTest.cpp
        src/services/StreetQueryDispatcher.cpp
        src/services/StreetQuery.cpp
        src/services/TileLoader.cpp
        src/services/RoadWorkerThreads.cpp
        src/services/VectorTileDecoder.cpp)
    target_include_directories(street_query_dispatcher_test PRIVATE src)
    target_link_libraries(street_query_dispatcher_test PRIVATE Qt6::Core Qt6::Sql Qt6::Test ZLIB::ZLIB)
    add_test(NAME street_query_dispatcher_test COMMAND street_query_dispatcher_test)

    qt_add_executable(road_match_dispatcher_test
        tests/RoadMatchDispatcherTest.cpp
        src/services/RoadMatchDispatcher.cpp
        src/services/RoadWorkerThreads.cpp
        src/services/RoadMatchDispatcher.h
        src/services/RoadMatcher.cpp
        src/services/VectorTileDecoder.cpp)
    target_include_directories(road_match_dispatcher_test PRIVATE src)
    target_link_libraries(road_match_dispatcher_test PRIVATE Qt6::Core Qt6::Test ZLIB::ZLIB)
    add_test(NAME road_match_dispatcher_test COMMAND road_match_dispatcher_test)

    qt_add_executable(boot_transition_test tests/BootTransitionTest.cpp
        src/core/BootTransition.cpp src/core/BootTransition.h)
    target_include_directories(boot_transition_test PRIVATE src)
    target_link_libraries(boot_transition_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME boot_transition_test COMMAND boot_transition_test)

    qt_add_executable(boot_wipe_test tests/BootWipeTest.cpp
        src/core/BootWipe.cpp src/core/BootWipe.h)
    target_include_directories(boot_wipe_test PRIVATE src)
    target_link_libraries(boot_wipe_test PRIVATE Qt6::Quick Qt6::Test)
    add_test(NAME boot_wipe_test COMMAND boot_wipe_test)
    set_tests_properties(boot_wipe_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    qt_add_executable(boot_handover_test tests/BootHandoverTest.cpp
        src/core/BootHandover.cpp src/core/BootHandover.h)
    target_include_directories(boot_handover_test PRIVATE src)
    target_link_libraries(boot_handover_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME boot_handover_test COMMAND boot_handover_test)

    qt_add_executable(hmi_latency_test tests/HmiLatencyTest.cpp
        src/core/HmiLatencyMonitor.cpp src/core/HmiLatencyMonitor.h)
    target_include_directories(hmi_latency_test PRIVATE src)
    target_link_libraries(hmi_latency_test PRIVATE Qt6::Quick Qt6::Test)
    add_test(NAME hmi_latency_test COMMAND hmi_latency_test)
    set_tests_properties(hmi_latency_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    qt_add_executable(road_match_search_bounds_test tests/RoadMatchSearchBoundsTest.cpp)
    target_include_directories(road_match_search_bounds_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(road_match_search_bounds_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME road_match_search_bounds_test COMMAND road_match_search_bounds_test)

    qt_add_executable(route_plan_test tests/RoutePlanTest.cpp)
    target_include_directories(route_plan_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(route_plan_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME route_plan_test COMMAND route_plan_test)

    qt_add_executable(route_plan_service_test
        tests/RoutePlanServiceTest.cpp
        src/services/RoutePlanService.cpp
        src/services/RoutePlanService.h
        src/routing/RouteModels.h
        src/core/AppConfig.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
    )
    target_include_directories(route_plan_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(route_plan_service_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME route_plan_service_test COMMAND route_plan_service_test)

    qt_add_executable(multi_leg_route_test tests/MultiLegRouteTest.cpp)
    target_include_directories(multi_leg_route_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(multi_leg_route_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME multi_leg_route_test COMMAND multi_leg_route_test)

    qt_add_executable(map_plan_geometry_test
        tests/MapPlanGeometryTest.cpp
        src/services/MapPlanGeometry.cpp
        src/services/MapPlanGeometry.h
        src/routing/RouteModels.h
    )
    target_include_directories(map_plan_geometry_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(map_plan_geometry_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME map_plan_geometry_test COMMAND map_plan_geometry_test)

    qt_add_executable(syncable_store_seed_test
        tests/SyncableStoreSeedTest.cpp
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/stores/VehicleStore.cpp
        src/stores/VehicleStore.h
        src/stores/EngineStore.cpp
        src/stores/EngineStore.h
        src/stores/TripStore.cpp
        src/stores/TripStore.h
        src/models/Enums.h
    )
    target_include_directories(syncable_store_seed_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(syncable_store_seed_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME syncable_store_seed_test COMMAND syncable_store_seed_test)

    qt_add_executable(battery_store_fields_test
        tests/BatteryStoreFieldsTest.cpp
        src/models/Enums.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/stores/BatteryStore.cpp
        src/stores/BatteryStore.h
        src/stores/CbBatteryStore.cpp
        src/stores/CbBatteryStore.h
    )
    target_include_directories(battery_store_fields_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(battery_store_fields_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME battery_store_fields_test COMMAND battery_store_fields_test)

    qt_add_executable(backup_battery_monitor_test
        tests/BackupBatteryMonitorTest.cpp
        src/models/Enums.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/stores/VehicleStore.cpp
        src/stores/VehicleStore.h
        src/stores/BatteryStore.cpp
        src/stores/BatteryStore.h
        src/stores/CbBatteryStore.cpp
        src/stores/CbBatteryStore.h
        src/stores/AuxBatteryStore.cpp
        src/stores/AuxBatteryStore.h
        src/services/BackupBatteryMonitor.cpp
        src/services/BackupBatteryMonitor.h
        src/services/ToastService.cpp
        src/services/ToastService.h
        src/services/NotificationService.cpp
        src/services/NotificationService.h
        src/services/AttentionPolicy.cpp
        src/services/AttentionPolicy.h
        src/l10n/Translations.cpp
        src/l10n/Translations.h
    )
    target_include_directories(backup_battery_monitor_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(backup_battery_monitor_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME backup_battery_monitor_test COMMAND backup_battery_monitor_test)

    qt_add_executable(charging_system_monitor_test
        tests/ChargingSystemMonitorTest.cpp
        src/models/Enums.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/stores/BatteryStore.cpp
        src/stores/BatteryStore.h
        src/stores/CbBatteryStore.cpp
        src/stores/CbBatteryStore.h
        src/stores/AuxBatteryStore.cpp
        src/stores/AuxBatteryStore.h
        src/stores/SettingsStore.cpp
        src/stores/SettingsStore.h
        src/services/ChargingSystemMonitor.cpp
        src/services/ChargingSystemMonitor.h
        src/services/ToastService.cpp
        src/services/ToastService.h
        src/services/NotificationService.cpp
        src/services/NotificationService.h
        src/services/AttentionPolicy.cpp
        src/services/AttentionPolicy.h
        src/stores/VehicleStore.cpp
        src/stores/VehicleStore.h
        src/l10n/Translations.cpp
        src/l10n/Translations.h
    )
    target_include_directories(charging_system_monitor_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(charging_system_monitor_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME charging_system_monitor_test COMMAND charging_system_monitor_test)

    qt_add_executable(map_info_screen_test tests/MapInfoScreenTest.cpp
        src/l10n/Translations.cpp src/l10n/Translations.h)
    target_include_directories(map_info_screen_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(map_info_screen_test PRIVATE Qt6::Quick Qt6::Test)
    add_test(NAME map_info_screen_test COMMAND map_info_screen_test)
    set_tests_properties(map_info_screen_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

    qt_add_executable(system_info_service_test
        tests/SystemInfoServiceTest.cpp
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
        src/services/SystemInfoService.cpp
        src/services/SystemInfoService.h
    )
    target_include_directories(system_info_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(system_info_service_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME system_info_service_test COMMAND system_info_service_test)

    qt_add_executable(low_soc_monitor_test
        tests/LowSocMonitorTest.cpp
        src/models/Enums.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/stores/BatteryStore.cpp
        src/stores/BatteryStore.h
        src/services/LowSocMonitor.cpp
        src/services/LowSocMonitor.h
        src/services/ToastService.cpp
        src/services/ToastService.h
        src/services/NotificationService.cpp
        src/services/NotificationService.h
        src/services/AttentionPolicy.cpp
        src/services/AttentionPolicy.h
        src/stores/VehicleStore.cpp
        src/stores/VehicleStore.h
        src/l10n/Translations.cpp
        src/l10n/Translations.h
    )
    target_include_directories(low_soc_monitor_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(low_soc_monitor_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME low_soc_monitor_test COMMAND low_soc_monitor_test)

    qt_add_executable(ota_monitor_test
        tests/OtaMonitorTest.cpp
        src/models/Enums.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/stores/OtaStore.cpp
        src/stores/OtaStore.h
        src/services/OtaMonitor.cpp
        src/services/OtaMonitor.h
        src/services/ToastService.cpp
        src/services/ToastService.h
        src/services/NotificationService.cpp
        src/services/NotificationService.h
        src/services/AttentionPolicy.cpp
        src/services/AttentionPolicy.h
        src/stores/VehicleStore.cpp
        src/stores/VehicleStore.h
        src/l10n/Translations.cpp
        src/l10n/Translations.h
    )
    target_include_directories(ota_monitor_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ota_monitor_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME ota_monitor_test COMMAND ota_monitor_test)

    qt_add_executable(boot_prefetch_test
        tests/BootPrefetchTest.cpp
        src/repositories/BootPrefetch.cpp
        src/repositories/BootPrefetch.h
        src/repositories/MdbRepository.h
    )
    target_include_directories(boot_prefetch_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${HIREDIS_INCLUDE_DIRS})
    target_link_directories(boot_prefetch_test PRIVATE ${HIREDIS_LIBRARY_DIRS})
    target_link_libraries(boot_prefetch_test PRIVATE Qt6::Core Qt6::Network Qt6::Test ${HIREDIS_LIBRARIES})
    add_test(NAME boot_prefetch_test COMMAND boot_prefetch_test)

    qt_add_executable(sound_cue_player_test
        tests/SoundCuePlayerTest.cpp
        src/services/SoundCuePlayer.cpp
        src/services/SoundCuePlayer.h
    )
    target_include_directories(sound_cue_player_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(sound_cue_player_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME sound_cue_player_test COMMAND sound_cue_player_test)

    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME sound_cue_generation_test
            COMMAND ${Python3_EXECUTABLE} -B
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_generate_sound_cues.py)
    endif()

    qt_add_executable(sound_cue_service_test
        tests/SoundCueServiceTest.cpp
        src/services/SoundCueService.cpp
        src/services/SoundCuePlayer.cpp
        src/services/SoundCuePlayer.h
        src/services/SoundCueService.h
        src/services/ToastService.cpp
        src/services/ToastService.h
        src/services/AttentionPolicy.cpp
        src/services/AttentionPolicy.h
        src/services/NotificationService.cpp
        src/services/NotificationService.h
        src/stores/VehicleStore.cpp
        src/stores/VehicleStore.h
        src/stores/BatteryStore.cpp
        src/stores/BatteryStore.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
    )
    target_include_directories(sound_cue_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(sound_cue_service_test PRIVATE
        SOUND_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/sounds")
    qt_add_resources(sound_cue_service_test sound_cue_test_resources
        PREFIX "/ScootUI"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES ${SOUND_CUE_FILES}
    )
    target_link_libraries(sound_cue_service_test PRIVATE Qt6::Core Qt6::Multimedia Qt6::Test)
    add_test(NAME sound_cue_service_test COMMAND sound_cue_service_test)

    qt_add_executable(enum_strings_test
        tests/EnumStringsTest.cpp
        src/models/EnumStrings.cpp
        src/models/EnumStrings.h
        src/models/Enums.h
    )
    target_include_directories(enum_strings_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(enum_strings_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME enum_strings_test COMMAND enum_strings_test)

    qt_add_executable(map_metadata_test
        tests/MapMetadataTest.cpp
        src/models/MapMetadata.h
        src/utils/FileOps.h
    )
    target_include_directories(map_metadata_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(map_metadata_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME map_metadata_test COMMAND map_metadata_test)

    qt_add_executable(file_ops_test tests/FileOpsTest.cpp src/utils/FileOps.h)
    target_include_directories(file_ops_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(file_ops_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME file_ops_test COMMAND file_ops_test)

    qt_add_executable(hdiff_patcher_test tests/HDiffPatcherTest.cpp src/utils/HDiffPatcher.h src/utils/FileOps.h)
    target_include_directories(hdiff_patcher_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(hdiff_patcher_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME hdiff_patcher_test COMMAND hdiff_patcher_test)

    qt_add_executable(map_delta_patcher_test tests/MapDeltaPatcherTest.cpp src/utils/MapDeltaPatcher.h src/utils/FileOps.h)
    target_include_directories(map_delta_patcher_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(map_delta_patcher_test PRIVATE Qt6::Core Qt6::Sql Qt6::Test ZLIB::ZLIB)
    add_test(NAME map_delta_patcher_test COMMAND map_delta_patcher_test)

    qt_add_executable(map_download_service_test
        tests/MapDownloadServiceTest.cpp
        src/services/MapDownloadService.cpp src/services/MapDownloadService.h
        src/utils/ZstdDecompressor.cpp src/utils/FileOps.h src/repositories/MdbRepository.h)
    target_include_directories(map_download_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${ZSTD_INCLUDE_DIRS})
    target_link_libraries(map_download_service_test PRIVATE Qt6::Core Qt6::Test Qt6::Network Qt6::Sql Qt6::Concurrent ZLIB::ZLIB ${ZSTD_LIBRARIES})
    add_test(NAME map_download_service_test COMMAND map_download_service_test)

    qt_add_executable(map_region_resolver_test
        tests/MapRegionResolverTest.cpp
        src/services/MapRegionResolver.h
    )
    target_include_directories(map_region_resolver_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(map_region_resolver_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME map_region_resolver_test COMMAND map_region_resolver_test)

    qt_add_executable(notification_service_test
        tests/NotificationServiceTest.cpp
        src/services/ToastService.cpp
        src/services/ToastService.h
        src/services/NotificationIngress.cpp
        src/services/NotificationIngress.h
        src/services/AttentionPolicy.cpp
        src/services/AttentionPolicy.h
        src/services/NotificationService.cpp
        src/services/NotificationService.h
        src/stores/VehicleStore.cpp
        src/stores/VehicleStore.h
        src/stores/SyncableStore.cpp
        src/stores/SyncableStore.h
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/repositories/InMemoryMdbRepository.h
    )
    target_include_directories(notification_service_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(notification_service_test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME notification_service_test COMMAND notification_service_test)

    find_package(Qt6 6.4 REQUIRED COMPONENTS QuickTest)
    qt_add_executable(notification_qml_test
        tests/NotificationQuickTest.cpp
        src/models/Enums.h
        src/models/EnumStrings.cpp
        src/services/BackupBatteryMonitor.cpp
        src/stores/BatteryStore.cpp
        src/stores/AuxBatteryStore.cpp
        src/stores/CbBatteryStore.cpp
        src/services/StreetQueryDispatcher.cpp
        src/services/StreetQuery.cpp
        src/services/RoadMatchDispatcher.cpp
        src/services/RoadMatcher.cpp
        src/services/RoadWorkerThreads.cpp
        src/services/ToastService.cpp
        src/services/ToastService.h
        src/services/NavigationService.cpp
        src/services/RoutePlanRpc.cpp
        src/services/RoutePlanService.cpp
        src/services/MapService.cpp
        src/services/MapPlanGeometry.cpp
        src/services/MapStyleComposer.cpp
        src/services/MapStyleMetadata.cpp
        src/services/RoadInfoService.cpp
        src/services/TileLoader.cpp
        src/services/VectorTileDecoder.cpp
        src/services/AddressDatabaseService.cpp
        src/services/FlatTrie.cpp
        src/services/AttentionPolicy.cpp
        src/services/NotificationService.cpp
        src/services/NotificationIngress.cpp
        src/routing/ValhallaClient.cpp
        src/l10n/Translations.cpp
        src/repositories/MdbRepository.h
        src/repositories/InMemoryMdbRepository.cpp
        src/stores/SyncableStore.cpp
        src/stores/GpsStore.cpp
        src/stores/NavigationStore.cpp
        src/stores/VehicleStore.cpp
        src/stores/SettingsStore.cpp
        src/stores/SpeedLimitStore.cpp
        src/stores/EngineStore.cpp
        src/stores/MotionStore.cpp
        src/stores/ThemeStore.cpp)
    target_include_directories(notification_qml_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(notification_qml_test PRIVATE
        ROUTE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/routes")
    target_link_libraries(notification_qml_test PRIVATE Qt6::QuickTest Qt6::Quick Qt6::Network Qt6::Sql Qt6::Concurrent ZLIB::ZLIB)
    file(GLOB NOTIFICATION_TEST_ICONS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/*.svg")
    qt_add_resources(notification_qml_test "notification_test_assets"
        PREFIX "/ScootUI"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES ${NOTIFICATION_TEST_ICONS}
              qml/widgets/components/MaterialIcon.qml
              assets/fonts/subset/Roboto-Regular.ttf
              assets/fonts/subset/Roboto-Bold.ttf
              assets/fonts/subset/Roboto-Medium.ttf
              assets/fonts/subset/MaterialSymbolsOutlined-Filled.ttf
              assets/fonts/subset/ScootUISymbols.ttf)
    # One ctest entry per file, so ctest -j runs them side by side: most of
    # their time is spent waiting on real animations, not on the CPU.
    file(GLOB NOTIFICATION_QML_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/tst_*.qml")
    foreach(qml_test ${NOTIFICATION_QML_TESTS})
        get_filename_component(qml_test_name ${qml_test} NAME_WE)
        string(REPLACE "tst_" "notification_qml_tests." qml_test_name ${qml_test_name})
        add_test(NAME ${qml_test_name}
            COMMAND notification_qml_test -input ${qml_test} -o -,txt)
        # COST makes ctest start these first; the longest of them sets the
        # duration of a parallel run.
        set_tests_properties(${qml_test_name} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen" COST 100)
    endforeach()

    qt_add_executable(maintenance_screen_test
        tests/MaintenanceScreenTest.cpp
        src/models/Enums.h
    )
    target_include_directories(maintenance_screen_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(maintenance_screen_test PRIVATE
        SCOOTUI_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(maintenance_screen_test PRIVATE Qt6::Quick Qt6::Qml Qt6::Test)
    add_test(NAME maintenance_screen_test COMMAND maintenance_screen_test)
    set_tests_properties(maintenance_screen_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
