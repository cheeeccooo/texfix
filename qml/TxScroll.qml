import QtQuick
import QtQuick.Controls
import Texfix

// Una pagina che scorre: solo in verticale, ferma ai bordi, senza rimbalzi. `scrolling`: si sta scorrendo, o si è
// scorso un momento fa (anche con la rotella o il trackpad): ciò che è pesante aspetta (TxReloader).
Flickable {
    id: root
    readonly property bool scrolling: moving || recent.running
    onContentYChanged: recent.restart()
    Timer { id: recent; interval: 250 }
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickableDirection: Flickable.VerticalFlick
    contentWidth: width
    ScrollBar.vertical: ScrollBar { policy: root.contentHeight > root.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
}
