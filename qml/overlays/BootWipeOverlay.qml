import QtQuick
import ScootUI.Boot 1.0

// Reveals the dashboard top down over the boot animation, behind a scan line
// that thins and fades as it goes, like the line revealing the logotype in
// the animation. Below the line the fill leaves the overlay plane transparent.
Item {
    id: wipe

    readonly property real progress: typeof bootWipe !== "undefined" && bootWipe ? bootWipe.progress : 1
    readonly property real edge: progress * height

    visible: progress < 1

    TransparentFill {
        y: wipe.edge
        width: wipe.width
        height: wipe.height - wipe.edge
    }

    Rectangle {
        width: wipe.width
        height: 4 - 2.5 * wipe.progress
        y: wipe.edge - height / 2
        color: "white"
        opacity: 1 - wipe.progress
    }
}
