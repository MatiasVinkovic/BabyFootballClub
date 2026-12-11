#include "ui/AppController.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QSqlDatabase>
#include <QProcess>
#include <map>
#include <algorithm>
#include <utility>

#include "core/Rank.h"

namespace babyfoot::ui {

namespace {

QVariantMap tournamentStateMap(const babyfoot::core::TournamentState& state) {
    QVariantList teams;
    for (const auto& team : state.teams) {
        QVariantList players;
        for (const auto& player : team.players) {
            players.push_back(QVariantMap{
                {QStringLiteral("pseudo"), player.pseudo},
                {QStringLiteral("stake"), player.stake}
            });
        }
        teams.push_back(QVariantMap{
            {QStringLiteral("number"), team.number},
            {QStringLiteral("players"), players},
            {QStringLiteral("points"), team.points},
            {QStringLiteral("wins"), team.wins},
            {QStringLiteral("losses"), team.losses},
            {QStringLiteral("goalsFor"), team.goalsFor},
            {QStringLiteral("goalsAgainst"), team.goalsAgainst}
        });
    }

    QVariantList fixtures;
    for (const auto& fixture : state.fixtures) {
        fixtures.push_back(QVariantMap{
            {QStringLiteral("number"), fixture.number},
            {QStringLiteral("phase"), fixture.phase},
            {QStringLiteral("teamA"), fixture.teamA},
            {QStringLiteral("teamAPartner"), fixture.teamAPartner},
            {QStringLiteral("teamB"), fixture.teamB},
            {QStringLiteral("teamBPartner"), fixture.teamBPartner},
            {QStringLiteral("scoreA"), fixture.scoreA},
            {QStringLiteral("scoreB"), fixture.scoreB},
            {QStringLiteral("winnerTeam"), fixture.winnerTeam},
            {QStringLiteral("complete"), fixture.complete}
        });
    }

    QVariantList standings;
    for (const auto& team : babyfoot::core::TournamentService::standings(state)) {
        standings.push_back(team.number);
    }
    return {
        {QStringLiteral("id"), state.id},
        {QStringLiteral("format"), state.format},
        {QStringLiteral("winningScore"), state.winningScore},
        {QStringLiteral("prizePool"), state.prizePool},
        {QStringLiteral("complete"), state.complete},
        {QStringLiteral("champion"), state.champion},
        {QStringLiteral("finalist"), state.finalist},
        {QStringLiteral("smallFinalWinner"), state.smallFinalWinner},
        {QStringLiteral("teams"), teams},
        {QStringLiteral("fixtures"), fixtures},
        {QStringLiteral("standings"), standings}
    };
}

} // namespace

AppController::AppController(babyfoot::core::PlayerService& playerService,
                             babyfoot::core::RegleService& regleService,
                             babyfoot::core::MatchService& matchService,
                             babyfoot::core::TournamentService& tournamentService,
                             QObject* parent)
    : QObject{parent},
      playerService_{playerService},
      regleService_{regleService},
    matchService_{matchService},
    tournamentService_{tournamentService} {
    connect(&refreshProcess_, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
        const bool succeeded = exitStatus == QProcess::NormalExit && exitCode == 0;
        const QString message = succeeded
            ? QStringLiteral("La base de données a été actualisée.")
            : QStringLiteral("Le script d'actualisation a échoué (code %1).")
                  .arg(exitCode);
        completeDatabaseRefresh(succeeded, message);
    });
    connect(&refreshProcess_, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            completeDatabaseRefresh(
                false,
                QStringLiteral("Impossible de lancer le script : %1")
                    .arg(refreshProcess_.errorString()));
        }
    });

    refreshPlayers();
        refreshLeaderboard();
        refreshTopPlayers();
    refreshRegles();
    refreshMatchHistory();
}

QStringList AppController::players() const {
    return players_;
}

int AppController::playerMmr(const QString& pseudo) const {
    for (const auto& player : playerService_.players({.format = 1, .competitive = true})) {
        if (player.pseudo == pseudo) {
            return player.mmr_ranked;
        }
    }
    return 0;
}

int AppController::minimumTournamentStake(const QString& pseudo) const {
    return babyfoot::core::TournamentService::minimumStakeForMmr(playerMmr(pseudo));
}

QVariantList AppController::regles() const {
    return regles_;
}

QVariantMap AppController::matchDetails(int matchId) {
    const auto match = matchService_.match(matchId);
    if (match.id == 0) {
        return {};
    }

    QVariantMap details{
        {QStringLiteral("id"), match.id},
        {QStringLiteral("format"), match.format},
        {QStringLiteral("competitive"), match.competitive},
        {QStringLiteral("teamAScore"), match.teamAScore},
        {QStringLiteral("teamBScore"), match.teamBScore},
        {QStringLiteral("playedAt"), match.playedAt}
    };

    QVariantList participants;
    for (const auto& participant : match.participantDetails) {
        participants.push_back(QVariantMap{
            {QStringLiteral("pseudo"), participant.pseudo},
            {QStringLiteral("team"), participant.team},
            {QStringLiteral("won"), participant.won}
        });
    }
    details.insert(QStringLiteral("participants"), participants);

    QVariantList events;
    for (const auto& event : match.events) {
        QString label = event.type;
        if (event.type == QStringLiteral("goal")) {
            label = QStringLiteral("But");
        } else if (event.type == QStringLiteral("own_goal")) {
            label = QStringLiteral("CSC");
        } else if (event.type == QStringLiteral("gamelle")) {
            label = QStringLiteral("Gamelle");
        }
        events.push_back(QVariantMap{
            {QStringLiteral("pseudo"), event.pseudo},
            {QStringLiteral("type"), label},
            {QStringLiteral("positionCode"), event.positionCode}
        });
    }
    details.insert(QStringLiteral("events"), events);
    return details;
}

QVariantMap AppController::startTournament(int format, int winningScore,
                                            const QVariantList& teams) {
    std::vector<babyfoot::core::TournamentTeam> tournamentTeams;
    tournamentTeams.reserve(static_cast<std::size_t>(teams.size()));
    for (int index = 0; index < teams.size(); ++index) {
        const QVariantMap teamValues = teams.at(index).toMap();
        babyfoot::core::TournamentTeam team;
        team.number = index + 1;
        for (const QVariant& playerValue :
             teamValues.value(QStringLiteral("players")).toList()) {
            const QVariantMap playerValues = playerValue.toMap();
            team.players.push_back({
                .pseudo = playerValues.value(QStringLiteral("pseudo")).toString().trimmed(),
                .stake = playerValues.value(QStringLiteral("stake")).toInt()
            });
        }
        tournamentTeams.push_back(std::move(team));
    }

    QString error;
    const auto state = tournamentService_.start(format, winningScore,
                                                std::move(tournamentTeams), error);
    if (!state) {
        return {
            {QStringLiteral("success"), false},
            {QStringLiteral("error"), error}
        };
    }
    refreshAfterMatch();
    return {
        {QStringLiteral("success"), true},
        {QStringLiteral("tournament"), tournamentStateMap(*state)}
    };
}

QVariantMap AppController::recordTournamentMatch(int tournamentId,
                                                  int fixtureNumber,
                                                  int format, int winningScore,
                                                  int scoreA, int scoreB,
                                                  const QVariantMap& matchData) {
    if (format < 1 || format > 3 || scoreA < 0 || scoreB < 0 ||
        (winningScore != 3 && winningScore != 5) ||
        scoreA > winningScore || scoreB > winningScore || scoreA == scoreB ||
        std::max(scoreA, scoreB) != winningScore ||
        matchData.value(QStringLiteral("winningScore")).toInt() != winningScore) {
        return {
            {QStringLiteral("success"), false},
            {QStringLiteral("error"), QStringLiteral("Le score du match ne correspond pas à la durée choisie.")}
        };
    }

    bool matchSaved = false;
    recordMatchInternal(format == 3 ? 2 : format, false, matchData, &matchSaved);
    if (!matchSaved) {
        return {
            {QStringLiteral("success"), false},
            {QStringLiteral("error"), QStringLiteral("Impossible d'enregistrer les statistiques du match.")}
        };
    }

    QString error;
    const auto state = tournamentService_.record(tournamentId, fixtureNumber,
                                                 scoreA, scoreB, error);
    if (!state) {
        return {
            {QStringLiteral("success"), false},
            {QStringLiteral("error"), error}
        };
    }
    if (state->complete) {
        refreshAfterMatch();
    }
    return {
        {QStringLiteral("success"), true},
        {QStringLiteral("tournament"), tournamentStateMap(*state)}
    };
}

QVariantMap AppController::abandonTournament(int tournamentId) {
    QString error;
    if (!tournamentService_.abandon(tournamentId, error)) {
        return {
            {QStringLiteral("success"), false},
            {QStringLiteral("error"), error}
        };
    }
    refreshAfterMatch();
    return {{QStringLiteral("success"), true}};
}

void AppController::poweroff() {
    const QString scriptPath = QStringLiteral("/home/yann/Desktop/poweroff.sh");
    if (!QProcess::startDetached(QStringLiteral("/bin/sh"), {scriptPath})) {
        qWarning() << "Impossible de lancer le script d'arrêt :" << scriptPath;
    }
}

void AppController::refreshDatabase() {
    if (databaseRefreshRunning_) {
        return;
    }

    databaseRefreshRunning_ = true;
    emit databaseRefreshRunningChanged();

    QSqlDatabase::database().close();
    refreshProcess_.setWorkingDirectory(QCoreApplication::applicationDirPath());
    refreshProcess_.start(QStringLiteral("/bin/sh"),
                          {QStringLiteral("/home/yann/Desktop/refresh.sh")});
}

void AppController::completeDatabaseRefresh(bool scriptSucceeded,
                                            const QString& message) {
    if (!databaseRefreshRunning_) {
        return;
    }

    QSqlDatabase database = QSqlDatabase::database();
    const bool databaseOpened = database.isValid() && database.open();
    if (databaseOpened) {
        refreshPlayers();
        refreshRegles();
        refreshMatchHistory();

        const QString selectedPseudo =
            selectedPlayer_.value(QStringLiteral("pseudo")).toString();
        selectedPlayer_.clear();
        emit selectedPlayerChanged();
        if (!selectedPseudo.isEmpty()) {
            selectPlayer(selectedPseudo);
        }
    }

    databaseRefreshRunning_ = false;
    emit databaseRefreshRunningChanged();

    if (!databaseOpened) {
        emit databaseRefreshFinished(
            false, QStringLiteral("Impossible de rouvrir la base de données."));
    } else {
        emit databaseRefreshFinished(scriptSucceeded, message);
    }
}

void AppController::refreshMatchHistory() {
    QVariantList history;
    for (const auto& match : matchService_.history()) {
        QVariantMap entry;
        entry.insert(QStringLiteral("id"), match.id);
        entry.insert(QStringLiteral("format"), match.format);
        entry.insert(QStringLiteral("competitive"), match.competitive);
        entry.insert(QStringLiteral("score"), QStringLiteral("%1 - %2")
                                                   .arg(match.teamAScore)
                                                   .arg(match.teamBScore));
        entry.insert(QStringLiteral("playedAt"), match.playedAt);
        entry.insert(QStringLiteral("participants"),
                     match.participants.join(QStringLiteral(", ")));
        history.push_back(entry);
    }
    matchHistory_ = std::move(history);
    emit matchHistoryChanged();
}

void AppController::addPlayer(const QString& pseudo) {
    if (pseudo.trimmed().isEmpty()) {
        return;
    }

    // playerService_.addPlayer attend déjà un QString !
    playerService_.addPlayer(pseudo.trimmed());
    refreshPlayers();
    refreshLeaderboard();
    refreshTopPlayers();
}

void AppController::addRegle(const QString& nom, const QString& contenu) {
    if (nom.trimmed().isEmpty() || contenu.trimmed().isEmpty()) {
        return;
    }

    // regleService attend des std::string
    regleService_.addRegle(nom.trimmed().toStdString(),
                           contenu.trimmed().toStdString());
    refreshRegles();
}

void AppController::selectPlayer(const QString& pseudo) {
    for (const auto& player : playerService_.players({.format = 1, .competitive = true})) {
        // player.pseudo est déjà un QString !
        if (player.pseudo != pseudo) {
            continue;
        }

        selectedPlayer_ = {
            {QStringLiteral("pseudo"), player.pseudo},
            {QStringLiteral("mmr"), player.mmr_ranked},
            {QStringLiteral("rank"), babyfoot::core::toString(player.rank())},
            {QStringLiteral("rankIcon"), babyfoot::core::rankIconUrl(player.rank().rank)},
            {QStringLiteral("goals"), player.stats.buts_marques},
            {QStringLiteral("ownGoals"), player.stats.csc},
            {QStringLiteral("usefulGoals"), player.stats.butsUtiles()},
            {QStringLiteral("gamelles"), player.stats.gamelles},
            {QStringLiteral("wins"), player.stats.victoires},
            {QStringLiteral("losses"), player.stats.defaites},
            {QStringLiteral("matchesPlayed"), player.stats.matchsJoues()},
        };
        emit selectedPlayerChanged();
        return;
    }
}

void AppController::incrementCounter() {
    ++counter_;
    emit counterChanged();
}

void AppController::setLeaderboardSort(const QString& sort) {
    static const QStringList sortOptions{
        QStringLiteral("mmr"), QStringLiteral("goals"),
        QStringLiteral("usefulGoals"), QStringLiteral("wins"),
        QStringLiteral("matches"), QStringLiteral("ownGoals"),
        QStringLiteral("losses"), QStringLiteral("gamelles")
    };
    if (!sortOptions.contains(sort) || leaderboardSort_ == sort) {
        return;
    }
    leaderboardSort_ = sort;
    refreshLeaderboard();
}

QVariantList AppController::recordMatch(int format, bool competitive,
                                        const QVariantMap& matchData) {
    return recordMatchInternal(format, competitive, matchData, nullptr);
}

QVariantList AppController::recordMatchInternal(int format, bool competitive,
                                                const QVariantMap& matchData,
                                                bool* succeeded) {
    if (succeeded) {
        *succeeded = false;
    }
    if (format != 1 && format != 2) {
    qWarning() << "Format de match invalide :" << format;
    return {};            // avant : return false;
}

    const babyfoot::core::GameMode mode{format, competitive};
    babyfoot::core::MatchRecord match;
    match.mode = mode;

    match.teamAScore = matchData.value(QStringLiteral("teamAScore")).toInt();
    match.teamBScore = matchData.value(QStringLiteral("teamBScore")).toInt();

    match.winningScore = matchData.value(QStringLiteral("winningScore"), 5).toInt();
    if (match.winningScore < 1 || match.winningScore > 10 ||
        (competitive && match.winningScore != 3 && match.winningScore != 5)) {
        qWarning() << "Nombre de points gagnants invalide :" << match.winningScore;
        return {};            // avant : return false;
    }

    const QVariantList participants = matchData.value(
        QStringLiteral("participants")).toList();
    for (const QVariant& result : participants) {
        const QVariantMap values = result.toMap();
        const QString pseudo = values.value(QStringLiteral("pseudo")).toString();
        if (pseudo.isEmpty()) {
            qWarning() << "Résultat de match sans joueur.";
            return {};
        }

        babyfoot::core::MatchParticipant participant;
        participant.pseudo = pseudo;
        participant.team = values.value(QStringLiteral("team")).toInt();
        participant.won = values.value(QStringLiteral("win")).toInt() != 0;
        participant.stats.buts_marques = values.value(QStringLiteral("goals")).toInt();
        participant.stats.csc = values.value(QStringLiteral("ownGoals")).toInt();
        participant.stats.gamelles = values.value(QStringLiteral("gamelles")).toInt();
        match.participants.push_back(participant);
    }

    const QVariantList events = matchData.value(QStringLiteral("events")).toList();
    for (const QVariant& eventValue : events) {
        const QVariantMap eventMap = eventValue.toMap();
        babyfoot::core::MatchEvent event;
        event.pseudo = eventMap.value(QStringLiteral("pseudo")).toString();
        event.type = eventMap.value(QStringLiteral("type")).toString();
        event.positionCode = eventMap.value(QStringLiteral("positionCode")).toInt();
        if (event.positionCode < 1 || event.positionCode > 11) {
            qWarning() << "Code de position invalide pour :" << event.pseudo;
            return {};
        }
        match.events.push_back(event);
    }

    // CODE POUR ANIMATION DE FIN DE MATCH
    std::map<int, QString> pseudoById;
    for (const auto& player : playerService_.players(mode)) {
        pseudoById[player.id] = player.pseudo;
    }

    const auto changes = playerService_.recordMatch(match);
    if (!changes) {
        return {};
    }
    if (succeeded) {
        *succeeded = true;
    }

    QVariantList results;
    for (const auto& change : *changes) {
        const QString pseudo = pseudoById[change.playerId];

        int team = 0;
        bool won = false;
        for (const auto& participant : match.participants) {
            if (participant.pseudo == pseudo) {
                team = participant.team;
                won = participant.won;
                break;
            }
        }

        const int oldMmr = change.newMmr - change.delta;
        QString oldRank;
        QString newRank;
        if (competitive) {
            oldRank = babyfoot::core::toString(babyfoot::core::rankFromMMR(oldMmr));
            newRank = babyfoot::core::toString(babyfoot::core::rankFromMMR(change.newMmr));
        }

        results.push_back(QVariantMap{
            {QStringLiteral("pseudo"), pseudo},
            {QStringLiteral("team"), team},
            {QStringLiteral("won"), won},
            {QStringLiteral("oldMmr"), oldMmr},
            {QStringLiteral("newMmr"), change.newMmr},
            {QStringLiteral("delta"), change.delta},
            {QStringLiteral("oldRank"), oldRank},
            {QStringLiteral("newRank"), newRank}
        });
    }

    refreshAfterMatch();
    return results;
}

QVariantList AppController::positionEventCounts(const QString& pseudo,
                                                const QString& eventType) {
    if (pseudo.trimmed().isEmpty()) {
        return {};
    }

    const auto players = playerService_.players({.format = 1, .competitive = true});
    for (const auto& player : players) {
        if (player.pseudo != pseudo) {
            continue;
        }

        QVariantList result;
        for (const int count : playerService_.eventCounts(
                 player.id, {.format = 1, .competitive = true}, eventType)) {
            result.append(count);
        }
        return result;
    }
    qWarning() << "Player introuvable pour les détails :" << pseudo;
    return {};
}

void AppController::refreshPlayers() {
    players_.clear();
    for (const auto& player : playerService_.players({.format = 1, .competitive = true})) {
        // player.pseudo est déjà un QString, pas besoin de covnersion donc
        players_.append(player.pseudo);
    }
    emit playersChanged();
    refreshLeaderboard();
    refreshTopPlayers();
}

void AppController::refreshLeaderboard() {
    auto players = playerService_.players({.format = 1, .competitive = true});
    const auto sortValue = [this](const auto& player) {
        if (leaderboardSort_ == QStringLiteral("goals")) return player.stats.buts_marques;
        if (leaderboardSort_ == QStringLiteral("usefulGoals")) return player.stats.butsUtiles();
        if (leaderboardSort_ == QStringLiteral("wins")) return player.stats.victoires;
        if (leaderboardSort_ == QStringLiteral("matches")) return player.stats.matchsJoues();
        if (leaderboardSort_ == QStringLiteral("ownGoals")) return player.stats.csc;
        if (leaderboardSort_ == QStringLiteral("losses")) return player.stats.defaites;
        if (leaderboardSort_ == QStringLiteral("gamelles")) return player.stats.gamelles;
        return player.mmr_ranked;
    };
    std::sort(players.begin(), players.end(), [&sortValue](const auto& left, const auto& right) {
        const int leftValue = sortValue(left);
        const int rightValue = sortValue(right);
        return leftValue == rightValue ? left.pseudo < right.pseudo : leftValue > rightValue;
    });

    leaderboard_.clear();
    int position = 1;
    for (const auto& player : players) {
        leaderboard_.push_back(QVariantMap{
            {QStringLiteral("position"), position++},
            {QStringLiteral("pseudo"), player.pseudo},
            {QStringLiteral("value"), sortValue(player)},
            {QStringLiteral("rankIcon"), babyfoot::core::rankIconUrl(player.rank().rank)}
        });
    }
    emit leaderboardChanged();
}

void AppController::refreshAfterMatch() {
    refreshPlayers();
    refreshLeaderboard();
    refreshTopPlayers();
    refreshMatchHistory();

    const QString selectedPseudo = selectedPlayer_.value(QStringLiteral("pseudo")).toString();
    if (!selectedPseudo.isEmpty()) {
        selectPlayer(selectedPseudo);
    }
}

void AppController::refreshTopPlayers() {
    QMap<QString, int> winsByPlayer;
    for (const auto& player : playerService_.players({.format = 1, .competitive = true})) {
        winsByPlayer[player.pseudo] = player.stats.victoires;
    }

    std::vector<std::pair<QString, int>> topPlayers;
    topPlayers.reserve(static_cast<std::size_t>(winsByPlayer.size()));
    for (auto it = winsByPlayer.cbegin(); it != winsByPlayer.cend(); ++it) {
        topPlayers.emplace_back(it.key(), it.value());
    }
    std::sort(topPlayers.begin(), topPlayers.end(), [](const auto& left, const auto& right) {
        return left.second == right.second ? left.first < right.first
                                           : left.second > right.second;
    });

    topPlayers_.clear();
    for (const auto& [pseudo, wins] : topPlayers) {
        topPlayers_.push_back(QVariantMap{
            {QStringLiteral("pseudo"), pseudo},
            {QStringLiteral("wins"), wins}
        });
    }
    emit topPlayersChanged();
}

void AppController::refreshRegles() {
    regles_.clear();
    for (const auto& regle : regleService_.regles()) {
        QVariantMap map;
        // Dans Regle, le champ s'appelle .titre (et non .nom)
        map.insert(QStringLiteral("nom"), QString::fromStdString(regle.titre));
        map.insert(QStringLiteral("contenu"), QString::fromStdString(regle.contenu));
        regles_.append(map);
    }
    emit reglesChanged();
}

}