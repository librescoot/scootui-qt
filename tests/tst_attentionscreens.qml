import QtQuick
import QtTest
import ScootUITest 1.0
import "../qml/screens"
import "../qml/widgets/components"

TestCase {
    name: "AttentionScreenGeometry"
    when: windowShown
    visible: true
    width: 480
    height: 480

    QtObject {
        id: themeStore
        property bool isDark: true
        property int fontDisplay: 96
        property int fontHero: 64
        property int fontXL: 48
        property int fontTitle: 20
        property int fontBody: 18
        property int fontCaption: 14
        property int fontMicro: 10
        property int radiusBar: 2
        property int radiusCard: 8
        property int radiusModal: 16
        property color backgroundColor: "black"
        property color borderColor: "#333333"
        property color textColor: "white"
        property color textSecondary: "gray"
        property color textHint: "gray"
        property color statusNeutral: "gray"
        property color statusSuccess: "green"
        property color statusWarning: "orange"
    }
    QtObject {
        id: engineStore
        property real speed: 0
        property real rawSpeed: 0
        property bool hasRawSpeed: false
        property int faultCode: 0
        property var faults: []
        property real motorCurrent: 0
        property real motorVoltage: 48
        property real odometer: 0
        property bool regenAvailable: true
        property string regenReason: ""
        property bool dataStale: false
    }
    QtObject {
        id: vehicleStore
        property int blinkerState: 3
        property real blinkOpacity: 1
        property bool isUnableToDrive: false
        property bool mainPower: true
        property int seatboxLock: 1
        property int state: 2
    }
    QtObject {
        id: notificationService
        property var presentation: ({})
        property bool telemetryTrustLost: false
        property string surface: ""
    }
    QtObject {
        id: mapService
        property bool isReady: true
        property real vehicleOffsetY: 80
        property real mapBearing: 0
        property real rawMapBearing: 0
        property real mapZoom: 16
        property real mapTilt: 60
        property real mapLatitude: 52.52
        property real mapLongitude: 13.405
        property string styleJson: ""
        property string routeGeoJson: ""
        property var mapThemeLayers: []
        property bool debugZoomEnabled: false
        signal vehiclePositionChanged()
    }
    QtObject {
        id: gpsStore
        property int gpsState: 2
        property bool hasRecentFix: true
        property bool hasTimestamp: true
        property real latitude: 52.52
        property real longitude: 13.405
        property string fix: "3d"
        property int satellitesUsed: 12
        property int satellitesVisible: 15
        property real eph: 5
        property real snr: 30
        property real hdop: 1
        property real pdop: 1
        property string mode: "gps"
        property real lastTtffSeconds: 5
        property string lastTtffMode: "warm"
        signal sampleChanged()
    }

    QtObject {
        id: odometerMilestoneService
        signal milestoneCelebrate(int intensity, string tag)
    }
    property var harness: null
    Component { id: nativeComponent; NativeAttentionHarness {} }
    SignalSpy { id: nativeEventCues; target: harness ? harness.notifications : null; signalName: "eventPresented" }
    SignalSpy { id: legacyToastCues; target: harness ? harness.toasts : null; signalName: "toastAdded" }

    readonly property var translations: harness ? harness.translations : ({
        language: "en", dateDayMonth: "%1 %2", monthAbbrev: function(month) { return "Jun" },
        powerRegen: "Regen", powerDischarge: "Power", statusBarDuration: "Duration",
        statusBarAvgSpeed: "Avg", statusBarTrip: "Trip", statusBarOdometer: "ODO", statusBarTotal: "Total", navUnavailable: "Navigation unavailable",
        mapWaitingForGps: "Waiting for GPS fix", navWaitingForAccuracy: "Waiting for better GPS accuracy to calculate route.",
        navWaitingForGpsRoute: "Waiting for recent GPS fix to calculate route.", navSetDestination: "Set a destination",
        navThen: "Then", navCalculating: "Calculating route", navRecalculating: "Recalculating route",
        navArrived: "Arrived"
    })

    Component { id: clusterComponent; ClusterScreen { width: 480; height: 480 } }
    Component { id: mapComponent; MapScreen { width: 480; height: 480 } }

    readonly property var navigation: ({kind: "nav", status: 2, maneuverType: 5, distance: 80,
                                      instruction: "Turn right onto Main Street", street: "Main Street",
                                      compactInstruction: "Turn right",
                                      remainingDuration: 1200, distanceToDestination: 6500, eta: "18:10"})
    readonly property string longTitle: "Multiple critical issues require attention before continuing your journey safely"
    readonly property string longBody: "Stop safely and check the vehicle before continuing; additional diagnostic details are available"
    readonly property var allCounts: ({error: 12, warning: 23, success: 34, info: 45, debug: 56})
    readonly property var largestCounts: ({error: 2147483647, warning: 2147483647, success: 2147483647, info: 2147483647, debug: 2147483647})
    readonly property var longNavigation: ({kind: "nav", status: 2, maneuverType: 17, distance: 80,
        instruction: "Take the third exit onto the very long road name towards the central railway station and continue straight ahead",
        nextStreet: "Central station", nextType: 5, showNextPreview: true,
        remainingDuration: 1200, distanceToDestination: 6500, eta: "18:10"})
    readonly property var states: [
        {name: "idle", main: {}, companion: {}},
        {name: "info", main: {kind: "info", priority: 4, title: "Phone connected"}},
        {name: "success", main: {kind: "success", priority: 3, title: "Download complete"}},
        {name: "warning-only", main: {kind: "warning", priority: 2, title: "Battery warning"}},
        {name: "navigation", main: navigation, companion: {}},
        {name: "navigation-success", main: navigation, companion: {kind: "success", priority: 3, title: "Download complete"}, queuedCounts: {info: 2}},
        {name: "navigation-info", main: navigation, companion: {kind: "info", priority: 4, title: "Trip updated"}},
        {name: "warning", main: {kind: "warning", priority: 2, title: "Battery warning"}, companion: navigation},
        {name: "critical", main: {kind: "critical", priority: 0, title: "Stop safely", body: "Check vehicle"}, companion: navigation},
        {name: "navigation-long-success-counts", main: longNavigation,
         companion: {kind: "success", priority: 3, title: longTitle, body: longBody}, queuedCounts: {success: 12, info: 23, debug: 34}},
        {name: "navigation-long-info-counts", main: longNavigation,
         companion: {kind: "info", priority: 4, title: longTitle, body: longBody}, queuedCounts: {info: 23, debug: 34}},
        {name: "warning-long-counts", main: {kind: "warning", priority: 2, title: longTitle, body: longBody},
         companion: longNavigation, queuedCounts: {warning: 23, success: 34, info: 45, debug: 56}},
        {name: "error-long-counts", main: {kind: "error", priority: 0, title: longTitle, body: longBody},
         companion: longNavigation, queuedCounts: allCounts},
        {name: "critical-long-counts", main: {kind: "critical", priority: 0, title: longTitle, body: longBody},
         companion: longNavigation, queuedCounts: allCounts},
        {name: "loading-success-counts", main: {kind: "nav", status: 3, maneuverType: 17, distance: 80},
         companion: {kind: "success", priority: 3, title: longTitle, body: longBody}, queuedCounts: {info: 23, debug: 34}},
        {name: "navigation-long-only", main: longNavigation, companion: {}},
        {name: "critical-largest-counts", main: {kind: "critical", priority: 0, title: longTitle, body: longBody},
         companion: longNavigation, queuedCounts: largestCounts},
        {name: "navigation-largest-counts", main: longNavigation,
         companion: {kind: "success", priority: 3, title: longTitle, body: longBody}, queuedCounts: largestCounts},
        {name: "error-long-only", main: {kind: "error", priority: 0, title: longTitle, body: longBody},
         companion: {}, queuedCounts: allCounts}
    ]
    // waitForRendering() returns early only when a new frame is swapped. On a
    // scene that is already up to date it sits out its whole 5 s timeout, so
    // ask for a frame first.
    function waitForFrame(item) {
        item.Window.window.update()
        verify(waitForRendering(item), "no frame was rendered")
    }

    function init() {
        notificationService.presentation = ({})
        notificationService.telemetryTrustLost = false
        engineStore.speed = 0
        themeStore.isDark = true
        themeStore.backgroundColor = "black"
        themeStore.textColor = "white"
        mapService.isReady = true
    }
    function point(item, screen) { return item.mapToItem(screen, item.width / 2, item.height / 2) }
    function matchesInk(pixel, ink) {
        return pixel.a > 0.9 && Math.abs(pixel.r - ink.r) < 0.06
                && Math.abs(pixel.g - ink.g) < 0.06 && Math.abs(pixel.b - ink.b) < 0.06
    }
    function maneuverPainted(screen, image, widget) {
        const box = findChild(widget, "maneuverIconBox")
        let icon
        let ink = widget.isDark ? Qt.rgba(1, 1, 1, 1) : Qt.rgba(33/255, 33/255, 33/255, 1)
        if (box.isRoundabout) {
            icon = findChild(widget, "mainRoundaboutIcon")
            if (!icon) return false
            if (!icon.hasMap && !widget.isDark) ink = Qt.rgba(0.2, 0.2, 0.2, 1)
        } else if (box.isKeepFork) {
            icon = findChild(widget, "maneuverForkIcon")
            if (icon.status !== Image.Ready) return false
        } else {
            icon = findChild(widget, "maneuverGlyph")
        }
        if (!icon || !icon.visible) return false
        const origin = icon.mapToItem(screen, 0, 0)
        // Restrict the screen pixels to the actual icon, entirely left of the
        // dial. Neither the speedometer arc nor the subdued ring is route ink.
        const dial = findChild(screen, "speedometerDial")
        if (dial) verify(origin.x + icon.width <= dial.mapToItem(screen, 0, 0).x)
        let painted = 0
        for (let y = Math.ceil(origin.y); y < Math.floor(origin.y + icon.height); ++y) {
            for (let x = Math.ceil(origin.x); x < Math.floor(origin.x + icon.width); ++x) {
                if (matchesInk(image.pixel(x, y), ink)) ++painted
            }
        }
        return painted >= 8
    }
    function verifyBadges(screen, image) {
        const counts = findChild(screen, "queuedNotificationCounts")
        if (!counts || !counts.hasCounts) return
        verify(counts.visible && counts.width > 0 && counts.height > 0)
        verify(counts.width <= 112)
        const renderer = findChild(screen, "attentionTurnByTurn") || findChild(screen, "attentionMainCard")
        const area = counts.mapToItem(renderer, 0, 0)
        verify(area.x >= 0 && area.y >= 0)
        verify(area.x + counts.width <= renderer.width + 1)
        verify(area.y + counts.height <= renderer.height + 1)
        for (const kind of counts.visibleKinds) {
            const badge = findChild(counts, "queuedCount_" + kind)
            compare(badge.text, "+" + counts.queuedCounts[kind])
            compare(badge.count, counts.queuedCounts[kind])
            verify(!badge.truncated)
            const local = badge.mapToItem(counts, 0, 0)
            verify(local.x >= 0 && local.y >= 0)
            verify(local.x + badge.width <= counts.width + 1)
            verify(local.y + badge.height <= counts.height + 1)
            const origin = badge.mapToItem(screen, 0, 0)
            let painted = 0
            for (let y = Math.ceil(origin.y); y < Math.floor(origin.y + badge.height); ++y)
                for (let x = Math.ceil(origin.x); x < Math.floor(origin.x + badge.width); ++x)
                    if (matchesInk(image.pixel(x, y), badge.color)) ++painted
            verify(painted >= 8, kind + " count must paint its severity ink")
        }
    }
    function capture(screen, name) {
        let image
        tryVerify(function() {
            image = grabImage(screen)
            for (const objectName of ["attentionTurnByTurn", "attentionCompanion"]) {
                const widget = findChild(screen, objectName)
                if (widget && widget.visible && (widget.navigating || widget.loading)
                        && !maneuverPainted(screen, image, widget)) return false
            }
            return image.width > 0 && image.height > 0
        }, 2000, name + ": maneuver ink must be rendered before capture")
        verifyBadges(screen, image)
        if (typeof captureDirectory !== "undefined" && captureDirectory.length > 0)
            image.save(captureDirectory + "/" + name + ".png")
    }
    TextMetrics { id: speedGlyphMetrics }
    function paintedGlyphBounds(digits, screen) {
        speedGlyphMetrics.font = digits.font
        speedGlyphMetrics.text = digits.text
        const glyphs = speedGlyphMetrics.tightBoundingRect
        verify(glyphs.width > 0 && glyphs.height > 0, "Speed readout must paint glyphs")
        const baseline = digits.mapToItem(screen, 0, digits.baselineOffset)
        return {left: Math.floor(baseline.x + glyphs.x), top: Math.floor(baseline.y + glyphs.y),
                right: Math.ceil(baseline.x + glyphs.x + glyphs.width),
                bottom: Math.ceil(baseline.y + glyphs.y + glyphs.height)}
    }
    function verifyUnobscuredGlyphs(screen, overlay, bounds, reference, stateName) {
        if (overlay.visible)
            verify(overlay.mapToItem(screen, 0, overlay.height).y <= bounds.top,
                   stateName + ": overlay must end above painted speed glyphs at " + bounds.top)
        const rendered = grabImage(screen)
        for (let y = bounds.top; y <= bounds.bottom; ++y) {
            for (let x = bounds.left; x <= bounds.right; ++x) {
                if (!Qt.colorEqual(rendered.pixel(x, y), reference.pixel(x, y)))
                    fail(stateName + ": obscured speed pixel " + x + "," + y)
            }
        }
    }
    function test_clusterAlignment_data() {
        const cases = []
        for (const dark of [true, false]) {
            for (const speed of [0, 8, 18, 28, 50, -1])
                cases.push({tag: (speed < 0 ? "dash" : "speed-" + speed) + (dark ? "-dark" : "-light"), speed: speed, dark: dark})
        }
        return cases
    }
    function test_clusterAlignment(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = createTemporaryObject(clusterComponent, this)
        verify(screen !== null)
        const speedometer = findChild(screen, "clusterSpeedometer")
        const dial = findChild(screen, "speedometerDial")
        const digits = findChild(screen, "speedometerDigits")
        const unit = findChild(screen, "speedometerUnit")
        const power = findChild(screen, "clusterPowerAndTelltales")
        const blinkers = findChild(screen, "clusterBlinkers")
        const overlay = findChild(screen, "clusterAttention")
        engineStore.speed = Math.max(0, data.speed)
        speedometer.animatedSpeed = Math.max(0, data.speed)
        notificationService.telemetryTrustLost = data.speed < 0
        waitForFrame(screen)
        const bounds = paintedGlyphBounds(digits, screen)
        const reference = grabImage(screen)
        for (const state of states) {
            notificationService.presentation = state
            waitForFrame(screen)
            const bodyHeight = 480 - 40 - screen.bottomBarHeight
            compare(speedometer.width, 480)
            compare(speedometer.height, bodyHeight)
            compare(speedometer.mapToItem(screen, 0, 0).y, 40)
            compare(dial.width, 300)
            compare(dial.height, 240)
            compare(dial.scale, 1)
            compare(point(dial, screen).x, 240)
            fuzzyCompare(point(dial, screen).y, 40 + bodyHeight / 2 - 20, 0.5)
            compare(digits.text, data.speed < 0 ? "—" : data.speed.toString())
            compare(digits.font.pixelSize, 96)
            fuzzyCompare(point(digits, screen).x, 240, 0.5)
            compare(point(digits, screen).y, 40 + bodyHeight / 2)
            // Established alignment: numeral box centre is 10 px above the arc's centre,
            // not independently centred inside a notification-shrunken instrument.
            const arcCentre = dial.mapToItem(screen, speedometer.centerX, speedometer.centerY)
            fuzzyCompare(arcCentre.y - point(digits, screen).y, 10, 0.5)
            compare(unit.mapToItem(screen, 0, 0).y, digits.mapToItem(screen, 0, digits.height).y - 12)
            compare(power.mapToItem(screen, 0, power.height).y, 480 - screen.bottomBarHeight - 8)
            verify(blinkers.visible && blinkers.showLeft && blinkers.showRight)
            compare(findChild(blinkers, "leftBlinkerImage").status, Image.Ready)
            compare(findChild(blinkers, "rightBlinkerImage").status, Image.Ready)
            verify(blinkers.y >= overlay.y + overlay.height)
            verify(blinkers.y + blinkers.height <= 480 - screen.bottomBarHeight)
            verify(blinkers.z > overlay.z)
            verifyUnobscuredGlyphs(screen, overlay, bounds, reference, state.name)
            if (data.speed === 28 && data.dark) {
                const counts = findChild(screen, "queuedNotificationCounts")
                const title = findChild(screen, "notificationTitle")
                const nav = findChild(screen, "attentionTurnByTurn") || findChild(screen, "attentionCompanion")
                console.info("LAYOUT", state.name, "dock", overlay.height,
                             "counts", counts ? counts.width + "x" + counts.height : "none",
                             "titleWidth", title ? title.maxWidth : 0, "navHeight", nav ? nav.height : 0,
                             "glyphTop", bounds.top)
            }
            capture(screen, "cluster-" + (data.speed < 0 ? "dash" : data.speed) + "-" + state.name + (data.dark ? "" : "-light"))
        }
    }
    function test_mapViewportAndMarker_data() {
        return [{tag: "dark", dark: true}, {tag: "light", dark: false}]
    }
    function test_mapViewportAndMarker(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = createTemporaryObject(mapComponent, this)
        verify(screen !== null)
        const viewport = findChild(screen, "mapViewport")
        const marker = findChild(screen, "mapVehicleMarker")
        const blinkers = findChild(screen, "mapBlinkers")
        const overlay = findChild(screen, "mapAttention")
        for (const offset of [0, 80, 120]) {
            mapService.vehicleOffsetY = offset
            for (const state of states) {
                notificationService.presentation = state
                waitForFrame(screen)
                compare(viewport.width, 480)
                compare(viewport.height, 480 - 40 - screen.bottomBarHeight)
                compare(viewport.mapToItem(screen, 0, 0).y, 40)
                compare(point(marker, viewport).x, viewport.width / 2)
                fuzzyCompare(point(marker, viewport).y, viewport.height / 2 + offset, 0.001)
                verify(marker.visible)
                verify(blinkers.visible && blinkers.showLeft && blinkers.showRight)
                compare(findChild(blinkers, "leftBlinkerImage").status, Image.Ready)
                compare(findChild(blinkers, "rightBlinkerImage").status, Image.Ready)
                verify(blinkers.y >= overlay.y + overlay.height)
                verify(blinkers.z > overlay.z)
                compare(mapService.vehicleOffsetY, offset)
                if (offset === 80) capture(screen, "map-" + state.name + (data.dark ? "" : "-light"))
            }
        }
    }
    function cleanup() {
        notificationService.presentation = ({})
        harness = null
    }

    function useNative(component) {
        harness = createTemporaryObject(nativeComponent, this)
        verify(harness !== null)
        compare(harness.vehicle.state, 2) // ReadyToDrive
        notificationService.presentation = Qt.binding(function() { return harness ? harness.notifications.presentation : ({}) })
        return createTemporaryObject(component || clusterComponent, this)
    }

    function test_nativeMapUpdateNotice_data() {
        const cases = []
        for (const language of ["en", "de"])
            for (const dark of [true, false])
                for (const map of [false, true])
                    for (const nav of [false, true])
                        cases.push({tag: language + (dark ? "-dark" : "-light")
                            + (map ? "-map" : "-cluster") + (nav ? "-nav" : "-alone"),
                            language: language, dark: dark, map: map, nav: nav})
        return cases
    }

    function test_nativeMapUpdateNotice(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = useNative(data.map ? mapComponent : clusterComponent)
        harness.translations.setLanguage(data.language)
        harness.notifications.surface = data.map ? "map" : "cluster"
        harness.park()
        verify(harness.vehicle.isParked())
        waitForFrame(screen)
        const overlay = findChild(screen, data.map ? "mapAttention" : "clusterAttention")
        const bounds = data.map ? null : paintedGlyphBounds(findChild(screen, "speedometerDigits"), screen)
        const reference = grabImage(screen)
        if (data.nav) {
            verify(harness.loadFixture("route1"))
            harness.approach()
        }
        harness.mapUpdate(true)
        waitForFrame(screen)
        const card = findChild(screen, data.nav ? "attentionCompanionNotification" : "attentionMainCard")
        verify(card !== null && card.visible)
        compare(card.entry.id, "map-update")
        compare(findChild(card, "notificationTitle").text, harness.translations.mapUpdateAvailableToast)
        if (bounds)
            verifyUnobscuredGlyphs(screen, overlay, bounds, reference, data.tag + "-visible")
        capture(screen, "native-map-update-visible-" + data.tag)
        harness.advance(4999)
        compare(card.entry.id, "map-update")
        harness.advance(1)
        waitForFrame(screen)
        verify(harness.notifications.mapUpdateAvailable)
        compare(overlay.hasCompanion, false)
        if (data.nav)
            compare(overlay.main.kind, "nav")
        else {
            compare(overlay.visible, false)
            compare(overlay.height, 0)
            compare(findChild(screen, "attentionMainRenderer").active, false)
        }
        if (bounds)
            verifyUnobscuredGlyphs(screen, overlay, bounds, reference, data.tag + "-expired")
        capture(screen, "native-map-update-expired-" + data.tag)
        harness.mapUpdate(true)
        compare(overlay.hasCompanion, false)
        compare(overlay.main.id === "map-update", false)
        harness.mapUpdate(false)
        harness.mapUpdate(true)
        waitForFrame(screen)
        compare((data.nav ? overlay.companion : overlay.main).id, "map-update")
        harness.ride()
        waitForFrame(screen)
        compare(overlay.hasCompanion, false)
        compare(overlay.main.id === "map-update", false)
        harness.park()
        waitForFrame(screen)
        compare(overlay.hasCompanion, false)
        compare(overlay.main.id === "map-update", false)
        verify(harness.notifications.mapUpdateAvailable)
    }

    function test_nativeBackupAuxTextFit_data() {
        const cases = []
        for (const language of ["en", "de"])
            for (const dark of [true, false])
                for (const nav of [false, true])
                    for (const counts of [false, true])
                        cases.push({tag: language + (dark ? "-dark" : "-light")
                            + (nav ? "-nav" : "-alone") + (counts ? "-counts" : ""),
                            language: language, dark: dark, nav: nav, counts: counts})
        return cases
    }

    function test_nativeBackupAuxTextFit(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = useNative()
        harness.translations.setLanguage(data.language)
        waitForFrame(screen)
        const overlay = findChild(screen, "clusterAttention")
        const bounds = paintedGlyphBounds(findChild(screen, "speedometerDigits"), screen)
        const reference = grabImage(screen)
        if (data.nav) {
            verify(harness.loadFixture("route1"))
            harness.approach()
        }
        nativeEventCues.clear()
        harness.removeMainBatteryParked()
        // Exercise the producer's normal 1500ms debounce, not its private raise().
        verify(harness.notifications.presentation.main.id !== "backup-aux-low")
        tryVerify(function() { return harness.notifications.presentation.main.id === "backup-aux-low" }, 2500)
        if (data.counts) {
            for (const kind of ["warning", "success", "info", "debug"])
                for (let i = 0; i < 12; ++i)
                    harness.notifications.publishCondition(kind + i, "test", "Queued " + kind, "",
                        kind === "warning" ? 2 : kind === "success" ? 3 : kind === "info" ? 4 : 5, kind)
        }
        waitForFrame(screen)
        const card = findChild(screen, "attentionMainCard")
        const title = findChild(card, "notificationTitle")
        const viewport = findChild(card, "notificationTextViewport")
        const expected = data.language === "en"
            ? "12V battery charge low. Please insert a charged main battery so the internal batteries don't run flat."
            : "12V-Ladestand niedrig. Bitte einen geladenen Hauptakku einsetzen, damit die internen Batterien nicht leer laufen."
        compare(title.text, expected)
        compare(title.text, harness.translations.warningBackupAuxLow)
        compare(card.entry.icon, "qrc:/ScootUI/assets/icons/librescoot-aux-battery-blank.svg")
        compare(findChild(card, "notificationIcon").text, MaterialIcon.iconWarningAmber)
        compare(title.elide, Text.ElideNone)
        verify(!title.truncated)
        verify(title.font.pixelSize >= 18)
        compare(card.overflowDistance, 0)
        verify(!card.scrolling && !viewport.clip)
        const origin = title.mapToItem(viewport, 0, 0)
        verify(origin.x >= 0 && origin.y >= 0)
        verify(origin.x + title.width <= viewport.width + 1)
        verify(origin.y + title.height <= viewport.height + 1)
        verifyUnobscuredGlyphs(screen, overlay, bounds, reference, data.tag)
        console.info("AUX-FIT", data.tag, "font", title.font.pixelSize, "lines", title.lineCount,
                     "text", title.width + "x" + title.height, "dock", overlay.height)
        capture(screen, "native-12v-" + data.tag)
        harness.ride()
        verify(harness.notifications.presentation.main.id !== "backup-aux-low")
        compare(harness.notifications.presentation.queuedCounts.warning || 0, data.counts ? 11 : 0)
    }

    function test_nativeOversizedScrollCapture_data() {
        return [{tag: "warning-dark", dark: true, severity: "warning"},
                {tag: "warning-light", dark: false, severity: "warning"},
                {tag: "info-dark", dark: true, severity: "info"},
                {tag: "info-light", dark: false, severity: "info"}]
    }

    function test_nativeOversizedScrollCapture(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = useNative()
        waitForFrame(screen)
        const overlay = findChild(screen, "clusterAttention")
        const bounds = paintedGlyphBounds(findChild(screen, "speedometerDigits"), screen)
        const reference = grabImage(screen)
        verify(harness.loadFixture("route1"))
        harness.approach()
        const titleString = ("Long notification with all details retained. ".repeat(4)).slice(0, 120)
        const bodyString = ("Please check the vehicle before continuing. These details scroll only when they cannot fit above the speed readout. ".repeat(6)).slice(0, 501) + " Final line"
        compare(bodyString.length, 512)
        verify(harness.receive(JSON.stringify({id: "long", title: titleString, body: bodyString,
            severity: data.severity, ttl_ms: 60000})))
        waitForFrame(screen)
        const card = findChild(screen, data.severity === "warning" ? "attentionMainCard" : "attentionCompanionNotification")
        const content = findChild(card, "notificationTextContent")
        const viewport = findChild(card, "notificationTextViewport")
        const title = findChild(card, "notificationTitle")
        const body = findChild(card, "notificationBody")
        compare(title.text, titleString)
        compare(body.text, bodyString)
        verify(!title.truncated && !body.truncated && body.visible)
        verify(card.overflowDistance > 0)
        compare(content.y, 0)
        verifyUnobscuredGlyphs(screen, overlay, bounds, reference, data.tag + "-start")
        capture(screen, "native-scroll-start-" + data.tag)
        tryCompare(content, "y", -card.overflowDistance, 30000)
        fuzzyCompare(body.mapToItem(viewport, 0, body.height).y, viewport.height, 0.1)
        verifyUnobscuredGlyphs(screen, overlay, bounds, reference, data.tag + "-end")
        capture(screen, "native-scroll-end-" + data.tag)
        harness.advance(59999)
        verify(card.visible)
        harness.advance(1)
        compare(harness.notifications.presentation.main.kind, "nav")
        compare(harness.notifications.presentation.companion, {})
    }

    function test_externalShortTtlDoesNotWaitForScroll() {
        const screen = useNative()
        verify(harness.receive(JSON.stringify({id: "short", title: "W".repeat(120),
            body: "W".repeat(512), severity: "warning", ttl_ms: 1000})))
        waitForFrame(screen)
        const card = findChild(screen, "attentionMainCard")
        verify(card.overflowDistance > 0)
        compare(findChild(card, "notificationTitle").text.length, 120)
        compare(findChild(card, "notificationBody").text.length, 512)
        harness.advance(999)
        verify(card.visible)
        harness.advance(1)
        compare(harness.notifications.presentation.main, {})
        waitForFrame(screen)
        compare(findChild(screen, "attentionMainRenderer").active, false)
    }

    function test_maneuverInkRejectsBackground_data() {
        return [{tag: "dark", dark: true}, {tag: "light", dark: false}]
    }
    function test_maneuverInkRejectsBackground(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = createTemporaryObject(clusterComponent, this)
        waitForFrame(screen)
        const background = grabImage(screen)
        for (const type of [2, 3, 17, 18]) {
            notificationService.presentation = {main: Object.assign({}, navigation, {maneuverType: type})}
            waitForFrame(screen)
            const widget = findChild(screen, "attentionTurnByTurn")
            verify(!maneuverPainted(screen, background, widget), "Background alone is not a maneuver")
            capture(screen, "maneuver-ink-" + type + "-" + data.tag)
        }
    }

    function test_specializedManeuverCaptureTransitions_data() {
        return [{tag: "dark", dark: true}, {tag: "light", dark: false}]
    }
    function test_specializedManeuverCaptureTransitions(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = createTemporaryObject(clusterComponent, this)
        for (const mode of ["full", "secondary", "companion"]) {
            for (const type of [2, 3, 17, 18]) {
                for (const status of [2, 1, 2, 3, 2]) {
                    const nav = Object.assign({}, navigation, {maneuverType: type, status: status})
                    notificationService.presentation = mode === "companion"
                        ? {main: {kind: "warning", priority: 2, title: "Warning"}, companion: nav}
                        : {main: nav, companion: mode === "secondary"
                           ? {kind: "success", priority: 3, title: "Download complete"} : {}}
                    waitForFrame(screen)
                    const widget = findChild(screen, mode === "companion" ? "attentionCompanion" : "attentionTurnByTurn")
                    const box = findChild(widget, "maneuverIconBox")
                    compare(box.isRoundabout, status === 2 && type >= 17)
                    compare(box.isKeepFork, status === 2 && type < 17)
                    compare(findChild(widget, "navigationLoadingIndicator").running, status !== 2)
                    capture(screen, "maneuver-transition-" + mode + "-" + type + "-" + status + "-" + data.tag)
                }
            }
        }
    }

    function test_nativeToastSuccessSecondary_data() {
        return [{tag: "dark", dark: true}, {tag: "light", dark: false}]
    }
    function test_nativeToastSuccessSecondary(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = useNative()
        nativeEventCues.clear()
        legacyToastCues.clear()
        verify(harness.loadFixture("route1"))
        harness.approach()
        harness.toasts.showInfo("Trip updated")
        harness.toasts.showSuccess("Download complete")
        waitForFrame(screen)
        compare(harness.notifications.presentation.main.kind, "nav")
        const secondary = findChild(screen, "attentionCompanionNotification")
        verify(secondary.visible)
        compare(secondary.entry.kind, "success")
        compare(secondary.entry.priority, 3)
        compare(findChild(secondary, "notificationTitle").text, "Download complete")
        const icon = findChild(secondary, "notificationIcon")
        compare(icon.text, MaterialIcon.iconCheckCircleOutline)
        verify(icon.color.g > icon.color.r && icon.color.g > icon.color.b)
        compare(findChild(screen, "queuedCount_info").count, 1)
        const rendered = grabImage(screen)
        const origin = icon.mapToItem(screen, 0, 0)
        let greenPixels = 0
        for (let y = Math.ceil(origin.y); y < Math.floor(origin.y + icon.height); ++y)
            for (let x = Math.ceil(origin.x); x < Math.floor(origin.x + icon.width); ++x) {
                const pixel = rendered.pixel(x, y)
                if (pixel.a > 0.9 && pixel.g > pixel.r + 0.1 && pixel.g > pixel.b + 0.1) ++greenPixels
            }
        verify(greenPixels >= 8, "Adapted success must paint a green icon")
        capture(screen, "harness-toast-success-" + data.tag)
        compare(nativeEventCues.count, 2)
        compare(nativeEventCues.signalArguments[1][0], "success")
        harness.toasts.showSuccess("Download complete")
        compare(nativeEventCues.count, 2)
        compare(legacyToastCues.count, 0)
        harness.toasts.showWarning("Warning")
        waitForFrame(screen)
        compare(findChild(screen, "queuedCount_success").count, 1)
        capture(screen, "harness-toast-success-queued-" + data.tag)
        harness.advance(2999)
        compare(harness.notifications.presentation.queuedCounts.success, 1)
        harness.advance(1)
        compare(harness.notifications.presentation.main.kind, "nav")
        compare(harness.notifications.presentation.companion, {})
    }

    function test_nativeNavigationSecondaryVisibility() {
        const screen = useNative()
        verify(harness.loadFixture("route1"))
        harness.approach()
        compare(harness.navigation.status, 2)
        verify(harness.receive(JSON.stringify({id: "a", title: "Trip updated", severity: "info"})))
        verify(harness.receive(JSON.stringify({id: "b", title: "Phone connected", severity: "info"})))
        waitForFrame(screen)
        const tbt = findChild(screen, "attentionTurnByTurn")
        verify(tbt.visible)
        let secondary = findChild(screen, "attentionCompanionNotification")
        verify(secondary.visible)
        compare(findChild(secondary, "notificationTitle").text, "Trip updated")
        compare(findChild(tbt, "queuedCount_info").count, 1)
        capture(screen, "harness-navigation-info")
        harness.advance(2000)
        verify(harness.receive(JSON.stringify({id: "a", title: "Trip updated again", severity: "info"})))
        harness.advance(2999)
        compare(findChild(secondary, "notificationTitle").text, "Trip updated again")
        harness.advance(1)
        compare(findChild(secondary, "notificationTitle").text, "Phone connected")
        verify(harness.receive(JSON.stringify({id: "done", title: "Download complete", severity: "success"})))
        waitForFrame(screen)
        compare(findChild(secondary, "notificationTitle").text, "Download complete")
        compare(findChild(tbt, "queuedCount_info").count, 2)
        capture(screen, "harness-navigation-success")
        verify(harness.receive(JSON.stringify({id: "error", title: "Stop safely", severity: "error"})))
        waitForFrame(screen)
        verify(findChild(screen, "attentionMainCard").visible)
        verify(findChild(screen, "attentionCompanion").visible)
        compare(findChild(findChild(screen, "attentionMainCard"), "queuedCount_success").count, 1)
        capture(screen, "harness-error-navigation-counts")
        verify(harness.receive(JSON.stringify({id: "error", action: "dismiss"})))
        verify(harness.receive(JSON.stringify({id: "done", action: "dismiss"})))
        harness.advance(5000)
        waitForFrame(screen)
        secondary = findChild(screen, "attentionCompanionNotification")
        compare(findChild(secondary, "notificationTitle").text, "Trip updated again")
        harness.advance(2000)
        waitForFrame(screen)
        verify(findChild(screen, "attentionTurnByTurn").visible)
        compare(harness.notifications.presentation.companion, {})
        compare(harness.notifications.presentation.queuedCounts, {})
        compare(findChild(screen, "speedometerDial").width, 300)
        compare(findChild(screen, "speedometerDial").height, 240)
    }

    function test_mapAccuracyWait_data() {
        return [
            {tag: "en-dark", language: "en", dark: true},
            {tag: "de-light", language: "de", dark: false},
            {tag: "de-dark", language: "de", dark: true},
            {tag: "en-light", language: "en", dark: false}
        ]
    }

    function test_mapAccuracyWait(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        themeStore.textColor = data.dark ? "white" : "black"
        const screen = useNative(mapComponent)
        harness.translations.setLanguage(data.language)
        screen.navStatus = 6
        screen.hasRecentFix = true
        screen.mapReady = true
        harness.notifications.publishCondition("navigation-accuracy-wait", "navigation",
                                               harness.translations.navWaitingForAccuracy, "", 4, "info")
        waitForFrame(screen)
        verify(!screen.showWaitingForGps)
        const dock = findChild(screen, "mapAttention")
        verify(dock.visible)
        const card = findChild(dock, "attentionMainCard")
        verify(card.visible)
        compare(findChild(card, "notificationTitle").text, harness.translations.navWaitingForAccuracy)
        verify(findChild(dock, "attentionTurnByTurn") === null)
        const blinkers = findChild(screen, "mapBlinkers")
        verify(blinkers.y >= dock.y + dock.height)
        verify(findChild(screen, "mapVehicleMarker").hasRecentFix === false)
        capture(screen, "accuracy-wait-card-" + data.tag)
        verify(harness.receive(JSON.stringify({id: "critical", title: "Stop safely", severity: "error"})))
        waitForFrame(screen)
        compare(findChild(dock, "notificationTitle").text, "Stop safely")
        compare(harness.notifications.presentation.queuedCounts.info, 1)
        verify(blinkers.y >= dock.y + dock.height)
        capture(screen, "accuracy-wait-critical-" + data.tag)
        verify(harness.receive(JSON.stringify({id: "critical", action: "dismiss"})))
        waitForFrame(screen)
        compare(findChild(dock, "notificationTitle").text, harness.translations.navWaitingForAccuracy)
        verify(harness.receive(JSON.stringify({id: "success", title: "Trip updated", severity: "success"})))
        waitForFrame(screen)
        compare(findChild(dock, "notificationTitle").text, "Trip updated")
        compare(harness.notifications.presentation.queuedCounts.info, 1)
        verify(harness.receive(JSON.stringify({id: "success", action: "dismiss"})))
        verify(harness.receive(JSON.stringify({id: "info", title: "Phone connected", severity: "info"})))
        waitForFrame(screen)
        compare(findChild(dock, "notificationTitle").text, harness.translations.navWaitingForAccuracy)
        harness.advance(5000)
        waitForFrame(screen)
        compare(findChild(dock, "notificationTitle").text, "Phone connected")
        verify(harness.receive(JSON.stringify({id: "info", action: "dismiss"})))
        screen.mapReady = false
        mapService.isReady = false
        verify(!screen.showWaitingForGps)
        verify(dock.visible)
        verify(!findChild(screen, "mapDestinationHint").visible)
        compare(findChild(dock, "notificationTitle").text, harness.translations.navWaitingForAccuracy)
        screen.hasRecentFix = false
        verify(screen.showWaitingForGps)
        harness.notifications.resolveCondition("navigation-accuracy-wait")
        compare(findChild(screen, "gpsWaitText").text, harness.translations.navWaitingForGpsRoute)
        tryVerify(function() { return !dock.visible })
    }

    function test_clusterAccuracyWait_data() { return test_mapAccuracyWait_data() }

    function test_clusterAccuracyWait(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = useNative(clusterComponent)
        harness.translations.setLanguage(data.language)
        harness.navigation.setDestination(52.53, 13.41, "Destination")
        tryCompare(harness.navigation, "status", 6)
        harness.notifications.publishCondition("navigation-accuracy-wait", "navigation",
                                               harness.translations.navWaitingForAccuracy, "", 4, "info")
        waitForFrame(screen)
        const dock = findChild(screen, "clusterAttention")
        verify(dock.visible)
        compare(findChild(dock, "notificationTitle").text, harness.translations.navWaitingForAccuracy)
        verify(findChild(dock, "attentionTurnByTurn") === null)
        const blinkers = findChild(screen, "clusterBlinkers")
        verify(blinkers.y >= dock.y + dock.height)
        capture(screen, "cluster-accuracy-wait-" + data.tag)
        harness.notifications.resolveCondition("navigation-accuracy-wait")
        tryVerify(function() { return !dock.visible })
    }

    function test_nativeWaitingForPosition_data() {
        const cases = []
        for (const surface of ["map", "cluster"])
            for (const dark of [true, false])
                cases.push({tag: surface + (dark ? "-dark" : "-light"), surface: surface, dark: dark})
        return cases
    }

    function test_nativeWaitingForPosition(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = useNative(data.surface === "map" ? mapComponent : clusterComponent)
        if (data.surface === "map") screen.hasRecentFix = false
        harness.navigation.setDestination(52.53, 13.41, "Destination")
        tryCompare(harness.navigation, "status", 6)
        if (data.surface === "map") {
            screen.navStatus = Qt.binding(function() { return harness.navigation.status })
            verify(screen.showWaitingForGps)
        }
        waitForFrame(screen)
        const dock = findChild(screen, data.surface === "map" ? "mapAttention" : "clusterAttention")
        verify(!dock.visible)
        compare(dock.height, 0)
        verify(findChild(dock, "attentionTurnByTurn") === null)
        capture(screen, "waiting-for-position-" + data.tag)

        verify(harness.receive(JSON.stringify({id: "info", title: "Phone connected", severity: "info"})))
        waitForFrame(screen)
        verify(dock.visible)
        compare(findChild(dock, "notificationTitle").text, "Phone connected")
        verify(findChild(dock, "attentionTurnByTurn") === null)
        verify(findChild(dock, "attentionCompanion") === null)
        verify(harness.receive(JSON.stringify({id: "info", action: "dismiss"})))
        waitForFrame(screen)
        verify(!dock.visible)
        compare(dock.height, 0)

        verify(harness.loadFixture("route1"))
        harness.approach()
        tryCompare(harness.navigation, "status", 2)
        tryVerify(function() {
            const card = findChild(dock, "attentionTurnByTurn")
            return card !== null && card.visible
        })
    }

    function test_nativeCalculatingRoute() {
        const screen = useNative()
        verify(harness.loadFixture("route1"))
        harness.calculate()
        tryCompare(harness.navigation, "status", 1)
        verify(harness.receive(JSON.stringify({id: "loading-info", title: "Trip updated", severity: "info"})))
        waitForFrame(screen)
        const tbt = findChild(screen, "attentionTurnByTurn")
        verify(tbt.visible)
        verify(findChild(tbt, "navigationLoadingIndicator").running)
        compare(findChild(tbt, "maneuverInstruction").text, harness.translations.navCalculating)
        verify(!findChild(tbt, "maneuverDistance").visible)
        verify(!findChild(tbt, "maneuverTripSummary").visible)
        verify(findChild(screen, "attentionCompanionNotification").visible)
        compare(harness.arrivalEvents, 0)
        wait(200) // Capture the loading indicator after its entrance animation.
        compare(harness.navigation.status, 1)
        waitForFrame(screen)
        capture(screen, "harness-calculating-route")
        harness.navigation.clearNavigation()
    }

    function test_nativeArrival_data() {
        const cases = []
        for (const dark of [true, false]) {
            for (const arrival of [
                {side: "right", fixture: "route1", type: 21, text: "Your destination is on your right"},
                {side: "left", fixture: "route3", type: 22, text: "Your destination is on your left"},
                {side: "unsided", fixture: "route6", type: 20, text: "Your destination is here"}])
                cases.push(Object.assign({}, arrival, {tag: arrival.side + (dark ? "" : "-light"), dark: dark}))
        }
        return cases
    }

    function test_nativeArrival(data) {
        themeStore.isDark = data.dark
        themeStore.backgroundColor = data.dark ? "black" : "white"
        const screen = useNative()
        verify(harness.loadFixture(data.fixture))
        harness.approach()
        compare(harness.navigation.status, 2)
        harness.arrive()
        waitForFrame(screen)
        compare(harness.navigation.status, 4)
        compare(harness.navigation.currentManeuverType, data.type)
        let tbt = findChild(screen, "attentionTurnByTurn")
        compare(findChild(tbt, "maneuverIconBox").mType, data.type)
        compare(findChild(tbt, "maneuverInstruction").text, data.text)
        verify(!findChild(tbt, "maneuverDistance").visible)
        let secondary = findChild(screen, "attentionCompanionNotification")
        verify(secondary.visible)
        compare(secondary.entry.kind, "success")
        compare(findChild(secondary, "notificationTitle").text, "You have arrived")
        capture(screen, "harness-arrival-" + data.tag)
        harness.translations.setLanguage("de")
        waitForFrame(screen)
        const german = data.type === 21 ? "Dein Ziel ist auf der rechten Seite"
                     : data.type === 22 ? "Dein Ziel ist auf der linken Seite" : "Dein Ziel ist hier"
        compare(findChild(tbt, "maneuverInstruction").text, german)
        harness.notifications.publishCondition("test-warning", "test", "Warning", "", 2, "warning")
        waitForFrame(screen)
        const compact = findChild(screen, "attentionCompanion")
        compare(findChild(compact, "maneuverIconBox").mType, data.type)
        compare(findChild(compact, "maneuverInstruction").text, german)
        harness.notifications.resolveCondition("test-warning")
        harness.translations.setLanguage("en")
        waitForFrame(screen)
        tbt = findChild(screen, "attentionTurnByTurn")
        secondary = findChild(screen, "attentionCompanionNotification")
        harness.arrive()
        harness.reconnect()
        wait(150) // Let NavigationService's store-refresh debounce run.
        verify(harness.recalculate())
        harness.depart()
        compare(harness.arrivalEvents, 1)
        compare(harness.navigation.status, 4)
        harness.advance(9999)
        verify(secondary.visible)
        harness.advance(1)
        compare(harness.notifications.presentation.companion, {})
        compare(harness.notifications.presentation.main.status, 4)
        compare(findChild(tbt, "maneuverInstruction").text, data.text)
        harness.navigation.clearNavigation()
        compare(harness.notifications.presentation.main, {})
        verify(harness.loadFixture(data.fixture))
        harness.arrive()
        compare(harness.arrivalEvents, 2)
        harness.depart()
        harness.calculate()
        tryCompare(harness.navigation, "status", 1)
        compare(harness.notifications.presentation.companion, {})
        compare(harness.navigation.status, 1)
        verify(harness.loadFixture(data.fixture))
        compare(harness.notifications.presentation.companion, {})
        compare(harness.navigation.status, 2)
    }

}
