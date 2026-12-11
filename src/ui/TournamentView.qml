import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: view

    Layout.fillWidth: true
    Layout.fillHeight: true
    radius: 22
    color: "#101827"
    border.color: "#25364D"
    border.width: 1

    property var tournament: ({})
    property bool matchVisible: false
    property bool resultError: false
    property string errorMessage: ""
    property int teamCardMaximumWidth: 800
    property int setupHeaderTitleMaximumWidth: 600
    readonly property int format: formatBox.currentIndex + 1
    readonly property int winningScore: scoreLimitBox.currentValue
    readonly property int maximumTeams: {
        var playersPerTeam = format === 2 ? 2 : 1
        var availableTeams = format === 2
                ? Math.ceil(appController.players.length / playersPerTeam)
                : appController.players.length
        return Math.max(2, availableTeams)
    }

    function canStart() {
        if (format === 3 && appController.players.length < 4)
            return false
        if (format !== 3 && appController.players.length < teamCount.value)
            return false
        if (teamCount.value < (format === 3 ? 4 : 2))
            return false
        var chosen = []
        for (var index = 0; index < teamRepeater.count; ++index) {
            var row = teamRepeater.itemAt(index)
            if (!row || !row.playerA ||
                row.stakeA < appController.minimumTournamentStake(row.playerA) ||
                row.stakeA > appController.playerMmr(row.playerA))
                return false
            if (chosen.some(function (selection) {
                    return selection.pseudo === row.playerA && selection.teamIndex !== index
                }))
                return false
            chosen.push({ pseudo: row.playerA, teamIndex: index })
            if (format === 2) {
                if (!row.playerB ||
                    row.stakeB < appController.minimumTournamentStake(row.playerB) ||
                    row.stakeB > appController.playerMmr(row.playerB) ||
                    chosen.some(function (selection) {
                        return selection.pseudo === row.playerB && selection.teamIndex !== index
                    }))
                    return false
                chosen.push({ pseudo: row.playerB, teamIndex: index })
            }
        }
        return true
    }

    function buildTeams() {
        var teams = []
        for (var index = 0; index < teamRepeater.count; ++index) {
            var row = teamRepeater.itemAt(index)
            var players = [{ pseudo: row.playerA, stake: row.stakeA }]
            if (format === 2)
                players.push({ pseudo: row.playerB, stake: row.stakeB })
            teams.push({ players: players })
        }
        return teams
    }

    function startTournament() {
        errorMessage = ""
        var result = appController.startTournament(format, winningScore, buildTeams())
        if (!result.success) {
            errorMessage = result.error
            return
        }
        tournament = result.tournament
    }

    function findTeam(number) {
        var teams = tournament.teams || []
        for (var index = 0; index < teams.length; ++index) {
            if (teams[index].number === number)
                return teams[index]
        }
        return null
    }

    function teamName(number) {
        var team = findTeam(number)
        if (!team)
            return "Équipe " + number
        return team.players.map(function (player) { return player.pseudo }).join(" & ")
    }

    function fixtureSideName(fixture, side) {
        var first = side === "A" ? fixture.teamA : fixture.teamB
        var partner = side === "A" ? fixture.teamAPartner : fixture.teamBPartner
        if (view.format === 3 || view.tournament.format === 3)
            return teamName(first) + " & " + teamName(partner)
        return teamName(first)
    }

    function fixtureSidePlayers(fixture, side) {
        var firstNumber = side === "A" ? fixture.teamA : fixture.teamB
        var partnerNumber = side === "A" ? fixture.teamAPartner : fixture.teamBPartner
        var firstTeam = findTeam(firstNumber)
        var players = firstTeam ? firstTeam.players.map(function (player) { return player.pseudo }) : []
        if (tournament.format === 3) {
            var partnerTeam = findTeam(partnerNumber)
            if (partnerTeam)
                players.push(partnerTeam.players[0].pseudo)
        }
        return players
    }

    function nextFixture() {
        var fixtures = tournament.fixtures || []
        for (var index = 0; index < fixtures.length; ++index) {
            if (!fixtures[index].complete)
                return fixtures[index]
        }
        return null
    }

    function launchNextMatch() {
        var fixture = nextFixture()
        if (!fixture)
            return
        matchPane.startTournamentMatch(
            fixtureSidePlayers(fixture, "A"),
            fixtureSidePlayers(fixture, "B"),
            tournament.format === 3 ? 2 : tournament.format,
            tournament.winningScore)
        matchVisible = true
    }

    function handleTournamentMatch(scoreA, scoreB, matchData) {
        var fixture = nextFixture()
        if (!fixture)
            return
        var result = appController.recordTournamentMatch(
            tournament.id, fixture.number, tournament.format,
            tournament.winningScore,
            scoreA, scoreB, matchData)
        matchVisible = false
        if (!result.success) {
            errorMessage = result.error
            return
        }
        tournament = result.tournament
    }

    function quitTournament() {
        var result = appController.abandonTournament(tournament.id)
        if (!result.success) {
            errorMessage = result.error
            return
        }
        matchVisible = false
        matchPane.matchStarted = false
        matchPane.tournamentControlled = false
        tournament = ({})
        errorMessage = "Tournoi quitté; toutes les mises ont été remboursées."
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 22
        spacing: 14
        visible: !view.matchVisible

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.maximumWidth: view.tournament.id ? 16777215 : view.setupHeaderTitleMaximumWidth
                text: view.tournament.id
                      ? "TOURNOI  ·  " + (view.tournament.format === 1 ? "SIMPLE"
                          : view.tournament.format === 2 ? "DOUBLE" : "CHACUN POUR SOI 2V2")
                      : "MODE TOURNOI"
                color: "#66D9EF"
                font.pixelSize: 12
                font.bold: true
                elide: Text.ElideRight
            }
            Button {
                visible: !!view.tournament.id && !view.tournament.complete
                enabled: view.nextFixture() !== null
                text: "Match suivant"
                Layout.preferredWidth: 142
                Layout.preferredHeight: 40
                onClicked: launchMatchDialog.open()
            }
            Button {
                visible: !!view.tournament.id && view.tournament.complete
                text: "Nouveau tournoi"
                Layout.preferredWidth: 142
                Layout.preferredHeight: 40
                onClicked: view.tournament = ({})
            }
            Button {
                visible: !!view.tournament.id && !view.tournament.complete
                text: "Quitter le tournoi"
                Layout.preferredWidth: 142
                Layout.preferredHeight: 40
                onClicked: quitDialog.open()
            }
            Button {
                visible: !view.tournament.id
                text: "Démarrer le tournoi"
                enabled: view.canStart()
                Layout.preferredWidth: 172
                Layout.preferredHeight: 40
                onClicked: view.startTournament()
                contentItem: Text {
                    text: parent.text
                    color: "#07131F"
                    font.pixelSize: 13
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    radius: 7
                    color: parent.enabled ? "#43D6E8" : "#334155"
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: !view.tournament.id
            text: view.format === 3
                ? "Sélectionnez les joueurs et fixez leur mise individuelle. Le total des mises constitue la cagnotte."
                : "Choisissez le format, formez les équipes et fixez la mise individuelle. Le total des mises constitue la cagnotte."
            color: "#A7B5C8"
            wrapMode: Text.WordWrap
            font.pixelSize: 12
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !view.tournament.id
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 14
                Label { text: "Format"; color: "#DCE7F4" }
                ComboBox {
                    id: formatBox
                    model: ["Simple", "Double", "Chacun pour soi 2v2"]
                    onCurrentIndexChanged: {
                        if (teamCount.value > view.maximumTeams)
                            teamCount.value = view.maximumTeams
                        var minimum = view.format === 3 ? 4 : 2
                        if (teamCount.value < minimum && view.maximumTeams >= minimum)
                            teamCount.value = minimum
                    }
                }
                Label { text: "Match en"; color: "#DCE7F4" }
                ComboBox {
                    id: scoreLimitBox
                    model: [
                        { text: "3 buts", value: 3 },
                        { text: "5 buts", value: 5 }
                    ]
                    valueRole: "value"
                    textRole: "text"
                }
                Label { text: view.format === 3 ? "Nombre de joueurs" : "Nombre d'équipes"; color: "#DCE7F4" }
                SpinBox {
                    id: teamCount
                    from: view.format === 3 ? Math.min(4, view.maximumTeams) : 2
                    to: view.maximumTeams
                    stepSize: 1
                    value: Math.min(4, view.maximumTeams)
                    editable: true
                    enabled: view.maximumTeams >= (view.format === 3 ? 4 : 2)
                }
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                ColumnLayout {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        id: teamRepeater
                        model: teamCount.value

                        delegate: Rectangle {
                            required property int index
                            property string playerA: playerABox.currentText
                            property string playerB: playerBBox.currentText
                            property int stakeA: stakeABox.value
                            property int stakeB: stakeBBox.value
                            Layout.fillWidth: true
                            Layout.maximumWidth: view.teamCardMaximumWidth
                            Layout.alignment: Qt.AlignLeft
                            Layout.preferredHeight: view.format === 2 ? 104 : 70
                            radius: 8
                            color: index % 2 === 0 ? "#14243A" : "#192638"
                            border.color: "#2A4562"

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 6
                                Label {
                                    text: (view.format === 3 ? "Joueur " : "Équipe ") + (index + 1)
                                    color: "#66D9EF"
                                    font.bold: true
                                    font.pixelSize: 12
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    ComboBox {
                                        id: playerABox
                                        Layout.fillWidth: true
                                        model: appController.players
                                        currentIndex: appController.players.length > index * (view.format === 2 ? 2 : 1)
                                                      ? index * (view.format === 2 ? 2 : 1) : 0
                                    }
                                    Label { text: "Mise"; color: "#A7B5C8"; font.pixelSize: 11 }
                                    SpinBox {
                                        id: stakeABox
                                        from: appController.minimumTournamentStake(playerABox.currentText)
                                        to: Math.max(from, appController.playerMmr(playerABox.currentText))
                                        stepSize: 10
                                        value: from
                                        editable: true
                                    }
                                    Label {
                                        text: "Min. " + appController.minimumTournamentStake(playerABox.currentText)
                                        color: "#8FA4BA"
                                        font.pixelSize: 10
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: view.format === 2
                                    ComboBox {
                                        id: playerBBox
                                        Layout.fillWidth: true
                                        model: appController.players
                                        currentIndex: appController.players.length > index * 2 + 1
                                                      ? index * 2 + 1
                                                      : Math.min(index * 2, appController.players.length - 1)
                                    }
                                    Label { text: "Mise"; color: "#A7B5C8"; font.pixelSize: 11 }
                                    SpinBox {
                                        id: stakeBBox
                                        from: appController.minimumTournamentStake(playerBBox.currentText)
                                        to: Math.max(from, appController.playerMmr(playerBBox.currentText))
                                        stepSize: 10
                                        value: from
                                        editable: true
                                    }
                                    Label {
                                        text: "Min. " + appController.minimumTournamentStake(playerBBox.currentText)
                                        color: "#8FA4BA"
                                        font.pixelSize: 10
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: view.errorMessage !== ""
            text: view.errorMessage
            color: "#FF8D8D"
            wrapMode: Text.WordWrap
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !!view.tournament.id
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: "Cagnotte : " + view.tournament.prizePool + " MMR"
                    color: "#F7C96B"
                    font.bold: true
                }
                Label {
                    visible: view.tournament.complete
                    text: "Vainqueur : " + view.teamName(view.tournament.champion)
                    color: "#66D9EF"
                    font.bold: true
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Label { text: "TABLEAU DES MATCHS"; color: "#A7B5C8"; font.pixelSize: 11; font.bold: true }
                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 6
                        model: view.tournament.fixtures || []
                        delegate: Rectangle {
                            required property var modelData
                            width: ListView.view.width
                            height: 54
                            radius: 7
                            color: modelData.complete ? "#173D35" : "#14243A"
                            border.color: modelData.complete ? "#2C765B" : "#2A4562"
                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.phase + "  ·  " + view.fixtureSideName(modelData, "A") + " / " + view.fixtureSideName(modelData, "B")
                                    color: "#EAF1F8"
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                                Label {
                                    text: modelData.complete ? modelData.scoreA + " - " + modelData.scoreB : "À jouer"
                                    color: modelData.complete ? "#66D9EF" : "#8FA4BA"
                                    font.bold: modelData.complete
                                }
                            }
                        }
                    }
                }

                ColumnLayout {
                    Layout.preferredWidth: 240
                    Layout.fillHeight: true
                    Label { text: view.tournament.format === 3 ? "CLASSEMENT INDIVIDUEL" : "CLASSEMENT DES POULES"; color: "#A7B5C8"; font.pixelSize: 11; font.bold: true }
                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 6
                        model: view.tournament.standings || []
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            width: ListView.view.width
                            height: 52
                            radius: 7
                            color: "#14243A"
                            border.color: "#2A4562"
                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 9
                                Label { text: "#" + (index + 1); color: "#F7C96B"; font.bold: true }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label { Layout.fillWidth: true; text: view.teamName(modelData); color: "#EAF1F8"; font.pixelSize: 11; elide: Text.ElideRight }
                                    Label {
                                        text: {
                                            var team = view.findTeam(modelData)
                                            return team ? team.wins + "V  " + team.losses + "D" : ""
                                        }
                                        color: "#8FA4BA"
                                        font.pixelSize: 10
                                    }
                                }
                                Label {
                                    text: {
                                        var team = view.findTeam(modelData)
                                        return team ? team.points + " pts" : ""
                                    }
                                    color: "#66D9EF"
                                    font.bold: true
                                }
                            }
                        }
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: view.tournament.complete
                    text: view.tournament.format === 3
                        ? "1er : cagnotte · 2e : mise doublée · 3e et 4e : mises remboursées."
                        : "Les mises des finalistes perdants" + (view.tournament.smallFinalWinner ? " et du vainqueur de la petite finale" : "") + " ont été remboursées en bonus. La cagnotte est versée au vainqueur."
                color: "#A7B5C8"
                wrapMode: Text.WordWrap
                font.pixelSize: 11
            }
        }
    }

    MatchView {
        id: matchPane
        anchors.fill: parent
        visible: view.matchVisible
        tournamentControlled: true
        onTournamentMatchFinished: function(scoreA, scoreB, matchData) {
            view.handleTournamentMatch(scoreA, scoreB, matchData)
        }
        onTournamentBackRequested: {
            matchPane.matchStarted = false
            view.matchVisible = false
        }
        onTournamentQuitRequested: quitDialog.open()
    }

    Dialog {
        id: launchMatchDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: "Confirmer le lancement"

        contentItem: Label {
            text: {
                var fixture = view.nextFixture()
                return fixture
                    ? "Lancer " + fixture.phase.toLowerCase() + " : " +
                      view.fixtureSideName(fixture, "A") + " contre " +
                      view.fixtureSideName(fixture, "B") + " ?"
                    : "Aucun match n'est disponible."
            }
            color: "#EAF1F8"
            wrapMode: Text.WordWrap
            Layout.preferredWidth: 340
        }

        footer: DialogButtonBox {
            standardButtons: DialogButtonBox.Cancel

            Button {
                text: "Lancer le match"
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }

            onAccepted: {
                launchMatchDialog.close()
                view.launchNextMatch()
            }
            onRejected: launchMatchDialog.close()
        }

        background: Rectangle {
            color: "#14243A"
            border.color: "#66D9EF"
            radius: 8
        }
    }

    Dialog {
        id: quitDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: "Quitter le tournoi ?"

        contentItem: Label {
            text: "Le tournoi sera annulé et toutes les mises seront remboursées. Les matchs déjà joués resteront dans les statistiques."
            color: "#EAF1F8"
            wrapMode: Text.WordWrap
            Layout.preferredWidth: 340
        }

        footer: DialogButtonBox {
            standardButtons: DialogButtonBox.Cancel

            Button {
                text: "Quitter et rembourser"
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }

            onAccepted: {
                quitDialog.close()
                view.quitTournament()
            }
            onRejected: quitDialog.close()
        }

        background: Rectangle {
            color: "#14243A"
            border.color: "#66D9EF"
            radius: 8
        }
    }
}