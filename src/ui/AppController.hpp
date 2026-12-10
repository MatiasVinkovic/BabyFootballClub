#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "core/PlayerService.hpp"
#include "core/RegleService.hpp"
#include "core/MatchService.hpp"
#include "core/TournamentService.hpp"

namespace babyfoot::ui {

class AppController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList players READ players NOTIFY playersChanged)
    Q_PROPERTY(int counter READ counter NOTIFY counterChanged)
    Q_PROPERTY(QVariantMap selectedPlayer READ selectedPlayer NOTIFY selectedPlayerChanged)
    Q_PROPERTY(QVariantList regles READ regles NOTIFY reglesChanged) // Uniformisé sur regles
    Q_PROPERTY(QVariantList matchHistory READ matchHistory NOTIFY matchHistoryChanged)
    Q_PROPERTY(QVariantList leaderboard READ leaderboard NOTIFY leaderboardChanged)
    Q_PROPERTY(QVariantList topPlayers READ topPlayers NOTIFY topPlayersChanged)
    Q_PROPERTY(bool databaseRefreshRunning READ databaseRefreshRunning
               NOTIFY databaseRefreshRunningChanged)
    Q_PROPERTY(QString leaderboardSort READ leaderboardSort NOTIFY leaderboardChanged)

public:
    explicit AppController(babyfoot::core::PlayerService& playerService,
                           babyfoot::core::RegleService& regleService,
                           babyfoot::core::MatchService& matchService,
                           babyfoot::core::TournamentService& tournamentService,
                           QObject* parent = nullptr);

    QStringList players() const;
    QVariantList regles() const; // Retourne bien un QVariantList
    QVariantList matchHistory() const { return matchHistory_; }
    QVariantList leaderboard() const { return leaderboard_; }
    QVariantList topPlayers() const { return topPlayers_; }
    bool databaseRefreshRunning() const { return databaseRefreshRunning_; }
    QString leaderboardSort() const { return leaderboardSort_; }

    int counter() const { return counter_; }
    QVariantMap selectedPlayer() const { return selectedPlayer_; }

    Q_INVOKABLE void addPlayer(const QString& pseudo);
    Q_INVOKABLE void selectPlayer(const QString& pseudo);
    Q_INVOKABLE int playerMmr(const QString& pseudo) const;
    Q_INVOKABLE int minimumTournamentStake(const QString& pseudo) const;
    Q_INVOKABLE void incrementCounter();
    Q_INVOKABLE void addRegle(const QString& nom, const QString& contenu); // addRegle
    Q_INVOKABLE void setLeaderboardSort(const QString& sort);
    Q_INVOKABLE QVariantList recordMatch(int format, bool competitive,
                                     const QVariantMap& matchData);
    Q_INVOKABLE QVariantList positionEventCounts(const QString& pseudo,
                                                  const QString& eventType);
    Q_INVOKABLE QVariantMap matchDetails(int matchId);
    Q_INVOKABLE QVariantMap startTournament(int format, int winningScore,
                                             const QVariantList& teams);
    Q_INVOKABLE QVariantMap recordTournamentMatch(int tournamentId,
                                                   int fixtureNumber,
                                                   int format, int winningScore,
                                                   int scoreA, int scoreB,
                                                   const QVariantMap& matchData);
    Q_INVOKABLE QVariantMap abandonTournament(int tournamentId);
    Q_INVOKABLE void poweroff();
    Q_INVOKABLE void refreshDatabase();

signals:
    void playersChanged();
    void counterChanged();
    void selectedPlayerChanged();
    void reglesChanged();
    void matchHistoryChanged();
    void leaderboardChanged();
    void topPlayersChanged();
    void databaseRefreshRunningChanged();
    void databaseRefreshFinished(bool success, const QString& message);

private:
    void refreshPlayers();
    void refreshRegles();
    void refreshMatchHistory();
    void refreshLeaderboard();
    void refreshTopPlayers();
    void refreshAfterMatch();
    void completeDatabaseRefresh(bool scriptSucceeded, const QString& message);
    QVariantList recordMatchInternal(int format, bool competitive,
                                     const QVariantMap& matchData, bool* succeeded);

    babyfoot::core::PlayerService& playerService_;
    babyfoot::core::RegleService& regleService_;
    babyfoot::core::MatchService& matchService_;
    babyfoot::core::TournamentService& tournamentService_;
    QProcess refreshProcess_;

    QStringList players_;
    QVariantMap selectedPlayer_;
    QVariantList regles_; // Stockage interne de la liste des règles
    QVariantList matchHistory_;
    QVariantList leaderboard_;
    QVariantList topPlayers_;
    int counter_ = 0;
    QString leaderboardSort_ = QStringLiteral("goals");
    bool databaseRefreshRunning_ = false;
};

}