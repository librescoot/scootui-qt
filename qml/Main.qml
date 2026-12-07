import QtQuick
import ScootUI 1.0
import "widgets/blinker"
import "widgets/shutdown"
import "overlays"

Window {
    id: root
    width: typeof appWidth !== "undefined" ? appWidth : 480
    height: typeof appHeight !== "undefined" ? appHeight : 480
    visible: true
    color: "black"
    title: "ScootUI"

    // In desktop/simulator mode, position left of centre so the simulator panel
    // sits beside it. The 900 and 64 mirror SimulatorWindow's width and uiGap.
    x: typeof simulator !== "undefined" ? Screen.width / 2 - (width + 900 + 64) / 2 : Screen.desktopAvailableWidth / 2 - width / 2
    y: Screen.height / 2 - height / 2

    // Simulator-only debugging keys. The vehicle has no keyboard, and these are
    // bound to the simulator service which does not exist outside sim mode.
    Shortcut {
        enabled: typeof simulator !== "undefined" && simulator !== null
        sequence: "+"
        onActivated: simulator.setAutoDriveTimeScale(simulator.autoDriveTimeScale() * 2)
    }
    Shortcut {
        enabled: typeof simulator !== "undefined" && simulator !== null
        sequence: "-"
        onActivated: simulator.setAutoDriveTimeScale(simulator.autoDriveTimeScale() / 2)
    }
    Shortcut {
        enabled: typeof simulator !== "undefined" && simulator !== null
        sequence: "0"
        onActivated: simulator.setAutoDriveTimeScale(1)
    }
    // Jump ahead 20 simulated seconds, enough to clear the maneuver in front.
    Shortcut {
        enabled: typeof simulator !== "undefined" && simulator !== null
        sequence: "f"
        onActivated: simulator.autoDriveSkip(20)
    }

    readonly property var allowedStates: [
        Scooter.VehicleState.Unknown,
        Scooter.VehicleState.ReadyToDrive,
        Scooter.VehicleState.Parked,
        // Hop-on owns its backlight delay. Keeping MaintenanceScreen unloaded
        // here prevents its independent timer from turning the display off
        // after a quick hop-on resume.
        Scooter.VehicleState.HopOn,
        Scooter.VehicleState.HopOnLearning,
        Scooter.VehicleState.ShuttingDown,
        Scooter.VehicleState.WaitingHibernation,
        Scooter.VehicleState.WaitingHibernationAdvanced,
        Scooter.VehicleState.WaitingHibernationSeatbox,
        Scooter.VehicleState.WaitingHibernationConfirm
    ]
    readonly property int vehicleState: typeof vehicleStore !== "undefined" ? vehicleStore.state : Scooter.VehicleState.Unknown
    readonly property int currentScreen: typeof screenStore !== "undefined" ? screenStore.currentScreen : 0

    readonly property bool showMaintenance: {
        // Prolonged Redis disconnect before ever connecting
        if (typeof connectionStore !== "undefined"
            && connectionStore.prolongedDisconnect
            && !connectionStore.hasEverConnected) return true
        if (allowedStates.indexOf(vehicleState) === -1) return true
        if (vehicleState === Scooter.VehicleState.Unknown && startupGraceElapsed) return true
        return false
    }

    // Show connection info only for genuine connection failures, not for locked/transitional states
    readonly property bool maintenanceShowConnectionInfo: {
        if (typeof connectionStore !== "undefined"
            && connectionStore.prolongedDisconnect
            && !connectionStore.hasEverConnected) return true
        if (vehicleState === Scooter.VehicleState.Unknown && startupGraceElapsed) return true
        return false
    }

    property bool startupGraceElapsed: false
    property bool keycardMasterCompletionPending: false

    function closeKeycardEnrollment() {
        keycardCloseTimer.stop()
        keycardMasterCompletionPending = false
        if (typeof screenStore !== "undefined"
                && screenStore.currentScreen === Scooter.ScreenMode.KeycardEnrollInfo)
            screenStore.closeKeycardEnrollInfo()
        if (typeof menuStore !== "undefined") menuStore.resume()
    }

    readonly property string notificationScreenshotPath: {
        if (typeof simulatorMode === "undefined" || !simulatorMode) return ""
        var args = Qt.application.arguments
        for (var i = 0; i < args.length; i++) {
            var prefix = "--notification-screenshot="
            if (args[i].indexOf(prefix) === 0) return args[i].substring(prefix.length)
        }
        return ""
    }

    readonly property string notificationScreenshotScreen: {
        if (typeof simulatorMode === "undefined" || !simulatorMode) return ""
        var args = Qt.application.arguments
        for (var i = 0; i < args.length; i++) {
            var prefix = "--notification-screen="
            if (args[i].indexOf(prefix) === 0) return args[i].substring(prefix.length)
        }
        return ""
    }

    Component.onCompleted: {
        if (notificationScreenshotScreen === "map" && typeof screenStore !== "undefined")
            screenStore.setScreen(Scooter.ScreenMode.Map)
        if (typeof keycardStore !== "undefined" && keycardStore.enrollActive
                && typeof screenStore !== "undefined") {
            keycardMasterCompletionPending = keycardStore.masterTeachIn
                                             || keycardStore.masterBootstrap
            screenStore.showKeycardEnrollInfo()
        }
    }

    Timer {
        id: startupTimer
        interval: 5000
        running: true
        onTriggered: root.startupGraceElapsed = true
    }

    Timer {
        interval: 3500
        running: root.notificationScreenshotPath !== ""
        repeat: false
        onTriggered: {
            if (!root.contentItem || !root.notificationScreenshotPath) return
            root.contentItem.grabToImage(function(result) {
                if (result.saveToFile(root.notificationScreenshotPath))
                    console.log("Notification screenshot saved to " + root.notificationScreenshotPath)
                else
                    console.warn("Notification screenshot failed: " + root.notificationScreenshotPath)
            })
        }
    }

    // Cancel startup timer when vehicle state becomes known; close parked-only
    // screens as soon as the scooter leaves the parked family, the same rule
    // MenuStore uses.
    Connections {
        target: typeof vehicleStore !== "undefined" ? vehicleStore : null
        function onStateChanged() {
            if (vehicleStore.state !== Scooter.VehicleState.Unknown) {
                startupTimer.stop()
            }
            if (vehicleStore.state !== Scooter.VehicleState.Unknown
                    && !vehicleStore.parked
                    && typeof screenStore !== "undefined") {
                if (screenStore.currentScreen === Scooter.ScreenMode.KeycardEnrollInfo)
                    root.closeKeycardEnrollment()
                else
                    screenStore.closeParkedScreens()
            }
        }
    }

    // Double-tap left brake opens menu on main screens.
    //
    // Debug is deliberately not one of them. It scrolls on left tap and its
    // content runs to about three viewports, so reaching the bottom takes a
    // run of taps; any two inside vehicle-service's 800 ms double-tap window
    // also emit double-tap, which opened the menu mid-scroll. It was also the
    // only screen carrying its own hint bar under the menu, so the menu's bar
    // landed on top of it. The screen's own 3 s hold covers the one thing the
    // menu was needed for there.
    Connections {
        id: doubleTapMenuOpener
        target: typeof inputHandler !== "undefined" ? inputHandler : null
        enabled: typeof menuStore !== "undefined" && !menuStore.isOpen
                 && (root.currentScreen === Scooter.ScreenMode.Cluster
                     || root.currentScreen === Scooter.ScreenMode.Map)
        function onLeftDoubleTap() {
            console.log("MENU: onLeftDoubleTap (currentScreen=" + root.currentScreen
                        + ", isOpen=" + menuStore.isOpen
                        + ", showMaintenance=" + root.showMaintenance + ")")
            menuStore.open()
        }
    }

    // Trace double-taps that miss the opener (Connections disabled because of
    // screen or isOpen). This fires whenever the opener's gate is false.
    Connections {
        target: typeof inputHandler !== "undefined" ? inputHandler : null
        enabled: !doubleTapMenuOpener.enabled
        function onLeftDoubleTap() {
            console.log("MENU: leftDoubleTap dropped by QML gate (currentScreen=" + root.currentScreen
                        + ", isOpen=" + (typeof menuStore !== "undefined" ? menuStore.isOpen : "?")
                        + ", showMaintenance=" + root.showMaintenance + ")")
        }
    }

    // Wire maintenanceShowConnectionInfo into loaded MaintenanceScreen
    Connections {
        target: screenLoader
        function onLoaded() {
            if (screenLoader.item && "showConnectionInfo" in screenLoader.item) {
                screenLoader.item.showConnectionInfo = Qt.binding(function() {
                    return root.maintenanceShowConnectionInfo
                })
            }
        }
    }

    Timer {
        id: keycardCloseTimer
        interval: 1500
        repeat: false
        onTriggered: root.closeKeycardEnrollment()
    }

    Connections {
        target: typeof keycardStore !== "undefined" ? keycardStore : null
        function syncEnrollmentScreen() {
            if (!keycardStore || typeof screenStore === "undefined") return
            if (keycardStore.enrollActive) {
                keycardCloseTimer.stop()
                root.keycardMasterCompletionPending = keycardStore.masterTeachIn
                                                      || keycardStore.masterBootstrap
                if (screenStore.currentScreen !== Scooter.ScreenMode.KeycardEnrollInfo) {
                    if (typeof menuStore !== "undefined" && menuStore.isOpen)
                        menuStore.closeForScreen()
                    screenStore.showKeycardEnrollInfo()
                }
            } else if (screenStore.currentScreen === Scooter.ScreenMode.KeycardEnrollInfo) {
                if (root.keycardMasterCompletionPending)
                    keycardCloseTimer.restart()
                else
                    root.closeKeycardEnrollment()
            }
        }
        function onLearnStateChanged() { syncEnrollmentScreen() }
        function onEnrollmentFeedbackChanged() {
            if (root.keycardMasterCompletionPending && !keycardStore.enrollActive
                    && keycardStore.scanStatus === "accepted")
                keycardCloseTimer.restart()
        }
    }
    // Screen switcher.
    //
    // Screens are loaded by URL, not through inline Component blocks. An inline
    // `Component { ClusterScreen {} }` makes engine.load() resolve that screen's
    // whole type tree (and the plugins it imports) before the first frame, for
    // all thirteen screens, although only one is ever shown at boot. By URL,
    // only the screen actually selected is resolved up front; the others are
    // compiled in the background once the first frame is on screen, see
    // preloadScreens() below.
    readonly property var screenUrls: ({
        cluster:       "screens/ClusterScreen.qml",
        map:           "screens/MapScreen.qml",
        maintenance:   "screens/MaintenanceScreen.qml",
        about:         "screens/AboutScreen.qml",
        debug:         "screens/DebugScreen.qml",
        motionDebug:   "screens/MotionDebugScreen.qml",
        address:       "screens/AddressSelectionScreen.qml",
        navSetup:      "screens/NavigationSetupScreen.qml",
        faults:        "screens/FaultsScreen.qml",
        doctor:        "screens/DoctorScreen.qml",
        smsInbox:      "screens/SmsInboxScreen.qml",
        tripHistory:   "screens/TripHistoryScreen.qml",
        cloudPairing:  "screens/CloudPairingScreen.qml",
        systemInfo:    "screens/SystemInfoScreen.qml",
        umsInfo:       "screens/UpdateModeInfoScreen.qml",
        updateChannel: "screens/UpdateChannelScreen.qml",
        hopOnInfo:     "screens/HopOnInfoScreen.qml",
        keycardEnroll: "screens/KeycardEnrollInfoScreen.qml"
    })

    Loader {
        id: screenLoader
        anchors.fill: parent
        source: {
            var maint = root.showMaintenance
            var screen = root.currentScreen
            // Diagnostics must remain readable when the board connection fails.
            if (maint && screen !== Scooter.ScreenMode.MotionDebug
                      && screen !== Scooter.ScreenMode.Doctor) {
                console.log("SCREEN: maintenance (showMaintenance=true, vehicleState=" + root.vehicleState + ")")
                return Qt.resolvedUrl(root.screenUrls.maintenance)
            }
            var name = "unknown"
            switch (screen) {
                case Scooter.ScreenMode.Cluster:         name = "cluster";       break
                case Scooter.ScreenMode.Map:             name = "map";           break
                case Scooter.ScreenMode.Debug:           name = "debug";         break
                case Scooter.ScreenMode.MotionDebug:     name = "motionDebug";   break
                case Scooter.ScreenMode.About:           name = "about";         break
                case Scooter.ScreenMode.Maintenance:     name = "maintenance";   break
                case Scooter.ScreenMode.AddressSelection:name = "address";       break
                case Scooter.ScreenMode.NavigationSetup: name = "navSetup";      break
                case Scooter.ScreenMode.Faults:          name = "faults";        break
                case Scooter.ScreenMode.Doctor:          name = "doctor";        break
                case Scooter.ScreenMode.SmsInbox:        name = "smsInbox";      break
                case Scooter.ScreenMode.TripHistory:     name = "tripHistory";   break
                case Scooter.ScreenMode.CloudPairing:    name = "cloudPairing";  break
                case Scooter.ScreenMode.SystemInfo:      name = "systemInfo";    break
                case Scooter.ScreenMode.UpdateModeInfo:  name = "umsInfo";       break
                case Scooter.ScreenMode.UpdateChannel:   name = "updateChannel"; break
                case Scooter.ScreenMode.HopOnInfo:       name = "hopOnInfo";     break
                case Scooter.ScreenMode.KeycardEnrollInfo:name = "keycardEnroll"; break
                default:                                 name = "cluster";       break
            }
            console.log("SCREEN: " + name + " (screen=" + screen + ")")
            if (name === "cluster")
                return ""
            return Qt.resolvedUrl(root.screenUrls[name])
        }
    }

    // The cluster lives in its own loader for the life of the process: built
    // hidden after the first frame so the switch at unlock costs one frame,
    // visible whenever the screen switcher selects it.
    readonly property bool clusterIsActive:
        !root.showMaintenance && screenLoader.source.toString() === ""
    Loader {
        id: clusterLoader
        anchors.fill: parent
        visible: root.clusterIsActive
        z: root.clusterIsActive ? 0 : -1
        asynchronous: !root.clusterIsActive
        active: root.clusterIsActive
                || (typeof bootGate !== "undefined" && bootGate.warmCluster)
        source: Qt.resolvedUrl(root.screenUrls.cluster)
        onStatusChanged: {
            if (status === Loader.Ready && typeof bootGate !== "undefined")
                bootGate.clusterWarmed()
            if (status === Loader.Error)
                console.warn("cluster failed to load: " + sourceComponent.errorString())
        }
    }
    readonly property Item activeScreen: root.clusterIsActive ? clusterLoader.item : screenLoader.item

    // Only the screen selector owns eligibility; a prewarmed hidden cluster
    // must not overwrite the visible map's notification surface.
    Binding {
        target: typeof notificationService !== "undefined" ? notificationService : null
        property: "surface"
        value: screenLoader.source.toString() === Qt.resolvedUrl(root.screenUrls.map).toString() ? "map" : "cluster"
    }

    // Compile the screens that are not on screen yet, in the background, so a
    // later switch pays only for creation. Runs once, after the first frame has
    // been presented; the cluster goes first because that is where a stand-by
    // or maintenance boot ends up. The components live in C++ so the engine
    // does not drop the compiled types from its cache.
    property bool screensPreloaded: false
    function preloadScreens() {
        if (root.screensPreloaded)
            return
        root.screensPreloaded = true
        var order = ["map", "maintenance", "about", "faults", "systemInfo",
                     "navSetup", "address", "debug", "motionDebug", "umsInfo",
                     "updateChannel", "hopOnInfo", "keycardEnroll"]
        var current = screenLoader.source.toString()
        for (var i = 0; i < order.length; i++) {
            var url = Qt.resolvedUrl(root.screenUrls[order[i]])
            if (url.toString() === current)
                continue
            if (typeof screenPreloader !== "undefined" && screenPreloader)
                screenPreloader.preload(url)
        }
    }
    // Not before the first frame and not before the cluster exists: on a
    // cluster boot the warm-up completes inside engine.load(), and twelve
    // asynchronous compilations started there compete with object creation
    // for the two cores.
    property bool firstFramePresented: false
    function maybePreloadScreens() {
        var clusterReady = typeof bootGate === "undefined" || bootGate.clusterWarm
        if (root.firstFramePresented && clusterReady)
            preloadScreens()
    }
    onFrameSwapped: {
        if (root.firstFramePresented)
            return
        root.firstFramePresented = true
        maybePreloadScreens()
    }
    Connections {
        target: typeof bootGate !== "undefined" ? bootGate : null
        function onClusterWarmChanged() { maybePreloadScreens() }
    }

    // Overlays (bottom to top stacking order).
    //
    // The two that can render in the first few seconds of boot (blinker
    // while idle-ready, toast if redis is slow to connect) are
    // instantiated eagerly. Everything else is wrapped in an async
    // Loader so engine.load() doesn't pay their instantiation cost on
    // the main thread — they load across the frames after first paint.
    // Each overlay's own `visible` binding still governs what shows
    // when; the Loader just controls when it exists.

    BlinkerOverlay {
        anchors.fill: parent
        z: 100
        topInset: 40
        bottomInset: root.activeScreen && typeof root.activeScreen.bottomBarHeight === "number"
                     ? root.activeScreen.bottomBarHeight : 48
        screenAllowed: root.currentScreen === Scooter.ScreenMode.Cluster
                       || root.currentScreen === Scooter.ScreenMode.Map
    }

    // Gated on the same condition as the overlay's own `visible`, because
    // merely existing costs real work here: it binds to the fastest-moving
    // fields there are (brightness, backlight, rpm, motor current, throttle)
    // and a binding that changes a Text marks it dirty and buys a frame even
    // while invisible. On a dark maintenance screen that was 7.6 fps of
    // rendering for an overlay nobody had asked for.
    Loader {
        anchors.fill: parent
        z: 50
        asynchronous: true
        active: typeof dashboardStore !== "undefined" && dashboardStore.debugMode === "overlay"
        sourceComponent: Component { DebugOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 915
        asynchronous: true
        sourceComponent: Component { ServiceModeOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 200
        asynchronous: true
        sourceComponent: Component {
            MenuOverlay {
                anchors.fill: parent
                blurSource: root.clusterIsActive ? clusterLoader : screenLoader
            }
        }
    }

    Loader {
        anchors.fill: parent
        z: 300
        asynchronous: true
        sourceComponent: Component {
            ShortcutMenuOverlay {
                anchors.fill: parent
                blurSource: root.clusterIsActive ? clusterLoader : screenLoader
            }
        }
    }

    Loader {
        anchors.fill: parent
        z: 920
        asynchronous: true
        sourceComponent: Component { OdometerMilestoneOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 925
        asynchronous: true
        sourceComponent: Component { MilestoneCelebrationOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 950
        asynchronous: true
        sourceComponent: Component { AutoLockCountdownOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 970
        asynchronous: true
        sourceComponent: Component { HopOnLearnOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 980
        asynchronous: true
        sourceComponent: Component { HopOnLockOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 1000
        asynchronous: true
        sourceComponent: Component { ShutdownOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 1100
        asynchronous: true
        sourceComponent: Component { UmsOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 1150
        asynchronous: true
        sourceComponent: Component { VersionOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 1200
        asynchronous: true
        sourceComponent: Component { ManualHibernationOverlay { anchors.fill: parent } }
    }

    Loader {
        anchors.fill: parent
        z: 1300
        asynchronous: true
        sourceComponent: Component { BluetoothPinCodeOverlay { anchors.fill: parent } }
    }

    // Above everything: only shown while the boot wipe reveals the dashboard.
    BootWipeOverlay {
        anchors.fill: parent
        z: 100000
    }
}
