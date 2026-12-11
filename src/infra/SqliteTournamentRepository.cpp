#include "infra/SqliteTournamentRepository.hpp"

#include <QDateTime>
#include <QDebug>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <algorithm>
#include <utility>

namespace babyfoot::infra {

namespace {

bool exec(QSqlQuery& query, const QString& sql, QString& error) {
    if (query.exec(sql)) {
        return true;
    }
    error = query.lastError().text();
    return false;
}

bool writeTeam(QSqlQuery& query, int tournamentId,
               const babyfoot::core::TournamentTeam& team, QString& error) {
    query.prepare(QStringLiteral(R"(
        INSERT INTO tournament_teams
            (tournament_id, team_number, points, wins, losses,
             goals_for, goals_against)
        VALUES (:tournament_id, :team_number, :points, :wins, :losses,
                :goals_for, :goals_against)
        ON CONFLICT(tournament_id, team_number) DO UPDATE SET
            points = excluded.points,
            wins = excluded.wins,
            losses = excluded.losses,
            goals_for = excluded.goals_for,
            goals_against = excluded.goals_against
    )"));
    query.bindValue(QStringLiteral(":tournament_id"), tournamentId);
    query.bindValue(QStringLiteral(":team_number"), team.number);
    query.bindValue(QStringLiteral(":points"), team.points);
    query.bindValue(QStringLiteral(":wins"), team.wins);
    query.bindValue(QStringLiteral(":losses"), team.losses);
    query.bindValue(QStringLiteral(":goals_for"), team.goalsFor);
    query.bindValue(QStringLiteral(":goals_against"), team.goalsAgainst);
    if (!query.exec()) {
        error = query.lastError().text();
        return false;
    }
    return true;
}

bool writeFixture(QSqlQuery& query, int tournamentId,
                  const babyfoot::core::TournamentFixture& fixture,
                  QString& error) {
    query.prepare(QStringLiteral(R"(
        INSERT INTO tournament_matches
            (tournament_id, fixture_number, phase, team_a, team_a_partner,
             team_b, team_b_partner,
             score_a, score_b, winner_team, complete)
        VALUES (:tournament_id, :fixture_number, :phase, :team_a, :team_a_partner,
            :team_b, :team_b_partner,
                :score_a, :score_b, :winner_team, :complete)
        ON CONFLICT(tournament_id, fixture_number) DO UPDATE SET
            phase = excluded.phase,
            team_a = excluded.team_a,
            team_a_partner = excluded.team_a_partner,
            team_b = excluded.team_b,
            team_b_partner = excluded.team_b_partner,
            score_a = excluded.score_a,
            score_b = excluded.score_b,
            winner_team = excluded.winner_team,
            complete = excluded.complete
    )"));
    query.bindValue(QStringLiteral(":tournament_id"), tournamentId);
    query.bindValue(QStringLiteral(":fixture_number"), fixture.number);
    query.bindValue(QStringLiteral(":phase"), fixture.phase);
    query.bindValue(QStringLiteral(":team_a"), fixture.teamA);
    query.bindValue(QStringLiteral(":team_a_partner"), fixture.teamAPartner);
    query.bindValue(QStringLiteral(":team_b"), fixture.teamB);
    query.bindValue(QStringLiteral(":team_b_partner"), fixture.teamBPartner);
    query.bindValue(QStringLiteral(":score_a"), fixture.scoreA);
    query.bindValue(QStringLiteral(":score_b"), fixture.scoreB);
    query.bindValue(QStringLiteral(":winner_team"), fixture.winnerTeam);
    query.bindValue(QStringLiteral(":complete"), fixture.complete ? 1 : 0);
    if (!query.exec()) {
        error = query.lastError().text();
        return false;
    }
    return true;
}

} // namespace

SqliteTournamentRepository::SqliteTournamentRepository(QString databasePath)
    : databasePath_{std::move(databasePath)} {}

bool SqliteTournamentRepository::initialize() {
    auto database = QSqlDatabase::database();
    if (!database.isOpen() && !database.open()) {
        qWarning() << "Ouverture SQLite pour les tournois impossible :"
                   << database.lastError().text();
        return false;
    }

    QString error;
    QSqlQuery query{database};
    const bool created =
        exec(query, R"(
            CREATE TABLE IF NOT EXISTS tournaments (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                format INTEGER NOT NULL CHECK (format IN (1, 2)),
                tournament_type TEXT NOT NULL DEFAULT 'standard',
                winning_score INTEGER NOT NULL DEFAULT 5 CHECK (winning_score IN (3, 5)),
                prize_pool INTEGER NOT NULL,
                status TEXT NOT NULL DEFAULT 'active',
                champion INTEGER NOT NULL DEFAULT 0,
                finalist INTEGER NOT NULL DEFAULT 0,
                small_final_winner INTEGER NOT NULL DEFAULT 0,
                payouts_applied INTEGER NOT NULL DEFAULT 0,
                created_at TEXT NOT NULL
            )
        )", error) &&
        exec(query, R"(
            CREATE TABLE IF NOT EXISTS tournament_teams (
                tournament_id INTEGER NOT NULL,
                team_number INTEGER NOT NULL,
                points INTEGER NOT NULL DEFAULT 0,
                wins INTEGER NOT NULL DEFAULT 0,
                losses INTEGER NOT NULL DEFAULT 0,
                goals_for INTEGER NOT NULL DEFAULT 0,
                goals_against INTEGER NOT NULL DEFAULT 0,
                PRIMARY KEY (tournament_id, team_number),
                FOREIGN KEY (tournament_id) REFERENCES tournaments(id)
            )
        )", error) &&
        exec(query, R"(
            CREATE TABLE IF NOT EXISTS tournament_players (
                tournament_id INTEGER NOT NULL,
                team_number INTEGER NOT NULL,
                slot_number INTEGER NOT NULL,
                player_id INTEGER NOT NULL,
                stake INTEGER NOT NULL CHECK (stake >= 10),
                PRIMARY KEY (tournament_id, team_number, slot_number),
                FOREIGN KEY (tournament_id, team_number)
                    REFERENCES tournament_teams(tournament_id, team_number),
                FOREIGN KEY (player_id) REFERENCES players(id)
            )
        )", error) &&
        exec(query, R"(
            CREATE TABLE IF NOT EXISTS tournament_matches (
                tournament_id INTEGER NOT NULL,
                fixture_number INTEGER NOT NULL,
                phase TEXT NOT NULL,
                team_a INTEGER NOT NULL,
                team_a_partner INTEGER NOT NULL DEFAULT 0,
                team_b INTEGER NOT NULL,
                team_b_partner INTEGER NOT NULL DEFAULT 0,
                score_a INTEGER NOT NULL DEFAULT 0,
                score_b INTEGER NOT NULL DEFAULT 0,
                winner_team INTEGER NOT NULL DEFAULT 0,
                complete INTEGER NOT NULL DEFAULT 0,
                PRIMARY KEY (tournament_id, fixture_number),
                FOREIGN KEY (tournament_id) REFERENCES tournaments(id)
            )
        )", error);
    if (!created) {
        qWarning() << "Schéma des tournois impossible :" << error;
        return false;
    }

    bool hasWinningScore = false;
    if (!query.exec(QStringLiteral("PRAGMA table_info(tournaments)"))) {
        qWarning() << "Lecture du schéma des tournois impossible :"
                   << query.lastError().text();
        return false;
    }
    while (query.next()) {
        if (query.value(1).toString() == QStringLiteral("winning_score")) {
            hasWinningScore = true;
            break;
        }
    }
    if (!hasWinningScore && !query.exec(QStringLiteral(
            "ALTER TABLE tournaments ADD COLUMN winning_score "
            "INTEGER NOT NULL DEFAULT 5"))) {
        qWarning() << "Migration de la durée des matchs de tournoi impossible :"
                   << query.lastError().text();
        return false;
    }

    const auto ensureColumn = [&query](const QString& table, const QString& column,
                                       const QString& definition) {
        if (!query.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table))) {
            return false;
        }
        while (query.next()) {
            if (query.value(1).toString() == column) {
                return true;
            }
        }
        return query.exec(QStringLiteral("ALTER TABLE %1 ADD COLUMN %2 %3")
                              .arg(table, column, definition));
    };
    if (!ensureColumn(QStringLiteral("tournaments"), QStringLiteral("tournament_type"),
                      QStringLiteral("TEXT NOT NULL DEFAULT 'standard'")) ||
        !ensureColumn(QStringLiteral("tournament_matches"), QStringLiteral("team_a_partner"),
                      QStringLiteral("INTEGER NOT NULL DEFAULT 0")) ||
        !ensureColumn(QStringLiteral("tournament_matches"), QStringLiteral("team_b_partner"),
                      QStringLiteral("INTEGER NOT NULL DEFAULT 0"))) {
        qWarning() << "Migration du mode chacun pour soi impossible :"
                   << query.lastError().text();
        return false;
    }

    query.prepare(QStringLiteral(
        "SELECT sql FROM sqlite_master WHERE type = 'table' "
        "AND name = 'tournament_players'"));
    if (!query.exec() || !query.next()) {
        qWarning() << "Vérification des mises de tournoi impossible :"
                   << query.lastError().text();
        return false;
    }
    const QString playerTableSql = query.value(0).toString();
    bool hasSlotNumber = false;
    std::vector<std::pair<int, QString>> primaryKeyColumns;
    if (!query.exec(QStringLiteral("PRAGMA table_info(tournament_players)"))) {
        qWarning() << "Lecture des emplacements de tournoi impossible :"
                   << query.lastError().text();
        return false;
    }
    while (query.next()) {
        const QString column = query.value(1).toString();
        hasSlotNumber = hasSlotNumber || column == QStringLiteral("slot_number");
        const int primaryKeyOrder = query.value(5).toInt();
        if (primaryKeyOrder > 0) {
            primaryKeyColumns.emplace_back(primaryKeyOrder, column);
        }
    }
    std::sort(primaryKeyColumns.begin(), primaryKeyColumns.end());
    const bool hasExpectedPrimaryKey = primaryKeyColumns.size() == 3 &&
        primaryKeyColumns[0].second == QStringLiteral("tournament_id") &&
        primaryKeyColumns[1].second == QStringLiteral("team_number") &&
        primaryKeyColumns[2].second == QStringLiteral("slot_number");
    if (!hasSlotNumber || !hasExpectedPrimaryKey ||
        playerTableSql.contains(QStringLiteral("stake >= 50"))) {
        const QString slotExpression = hasSlotNumber
            ? QStringLiteral("slot_number")
            : QStringLiteral("ROW_NUMBER() OVER (PARTITION BY tournament_id, team_number ORDER BY player_id) - 1");
        if (!exec(query, R"(
                CREATE TABLE tournament_players_new (
                    tournament_id INTEGER NOT NULL,
                    team_number INTEGER NOT NULL,
                    slot_number INTEGER NOT NULL,
                    player_id INTEGER NOT NULL,
                    stake INTEGER NOT NULL CHECK (stake >= 10),
                    PRIMARY KEY (tournament_id, team_number, slot_number),
                    FOREIGN KEY (tournament_id, team_number)
                        REFERENCES tournament_teams(tournament_id, team_number),
                    FOREIGN KEY (player_id) REFERENCES players(id)
                )
            )", error) ||
            !exec(query, QStringLiteral(R"(
                INSERT INTO tournament_players_new
                    (tournament_id, team_number, slot_number, player_id, stake)
                SELECT tournament_id, team_number, %1, player_id, stake
                FROM tournament_players
            )").arg(slotExpression), error) ||
            !exec(query, QStringLiteral("DROP TABLE tournament_players"), error) ||
            !exec(query, QStringLiteral(
                "ALTER TABLE tournament_players_new RENAME TO tournament_players"), error)) {
            qWarning() << "Migration des emplacements de tournoi impossible :" << error;
            return false;
        }
    }
    return true;
}

bool SqliteTournamentRepository::create(babyfoot::core::TournamentState& state,
                                        QString& error) {
    auto database = QSqlDatabase::database();
    if (!database.transaction()) {
        error = database.lastError().text();
        return false;
    }

    QSqlQuery query{database};
    query.prepare(QStringLiteral(R"(
        INSERT INTO tournaments (format, tournament_type, winning_score, prize_pool, created_at)
        VALUES (:format, :tournament_type, :winning_score, :prize_pool, :created_at)
    )"));
    query.bindValue(QStringLiteral(":format"), state.format == 3 ? 2 : state.format);
    query.bindValue(QStringLiteral(":tournament_type"),
                    state.format == 3 ? QStringLiteral("free_for_all")
                                      : QStringLiteral("standard"));
    query.bindValue(QStringLiteral(":winning_score"), state.winningScore);
    query.bindValue(QStringLiteral(":prize_pool"), state.prizePool);
    query.bindValue(QStringLiteral(":created_at"), QDateTime::currentDateTimeUtc());
    if (!query.exec()) {
        error = query.lastError().text();
        database.rollback();
        return false;
    }
    state.id = query.lastInsertId().toInt();

    for (auto& team : state.teams) {
        if (!writeTeam(query, state.id, team, error)) {
            database.rollback();
            return false;
        }
        int slotNumber = 0;
        for (auto& player : team.players) {
            query.prepare(QStringLiteral(
                "SELECT id, mmr_ranked FROM players WHERE pseudo = :pseudo"));
            query.bindValue(QStringLiteral(":pseudo"), player.pseudo);
            if (!query.exec() || !query.next()) {
                error = QStringLiteral("Joueur introuvable : %1").arg(player.pseudo);
                database.rollback();
                return false;
            }
            player.playerId = query.value(0).toInt();
            const int currentMmr = query.value(1).toInt();
            const int minimumStake =
                babyfoot::core::TournamentService::minimumStakeForMmr(currentMmr);
            if (player.stake < minimumStake) {
                error = QStringLiteral("%1 doit miser au moins %2 MMR avec son rang actuel.")
                            .arg(player.pseudo).arg(minimumStake);
                database.rollback();
                return false;
            }
            if (player.stake > currentMmr) {
                error = QStringLiteral("%1 n'a pas assez de MMR pour cette mise.")
                            .arg(player.pseudo);
                database.rollback();
                return false;
            }

            query.prepare(QStringLiteral(R"(
                UPDATE players SET mmr_ranked = mmr_ranked - :stake
                WHERE id = :player_id AND mmr_ranked >= :stake
            )"));
            query.bindValue(QStringLiteral(":stake"), player.stake);
            query.bindValue(QStringLiteral(":player_id"), player.playerId);
            if (!query.exec() || query.numRowsAffected() != 1) {
                error = query.lastError().text().isEmpty()
                    ? QStringLiteral("Le MMR de %1 a changé, mise impossible.").arg(player.pseudo)
                    : query.lastError().text();
                database.rollback();
                return false;
            }

            query.prepare(QStringLiteral(R"(
                INSERT INTO tournament_players
                    (tournament_id, team_number, slot_number, player_id, stake)
                VALUES (:tournament_id, :team_number, :slot_number, :player_id, :stake)
            )"));
            query.bindValue(QStringLiteral(":tournament_id"), state.id);
            query.bindValue(QStringLiteral(":team_number"), team.number);
            query.bindValue(QStringLiteral(":slot_number"), slotNumber++);
            query.bindValue(QStringLiteral(":player_id"), player.playerId);
            query.bindValue(QStringLiteral(":stake"), player.stake);
            if (!query.exec()) {
                error = query.lastError().text();
                database.rollback();
                return false;
            }
        }
    }

    for (const auto& fixture : state.fixtures) {
        if (!writeFixture(query, state.id, fixture, error)) {
            database.rollback();
            return false;
        }
    }
    if (!database.commit()) {
        error = database.lastError().text();
        database.rollback();
        return false;
    }
    return true;
}

bool SqliteTournamentRepository::load(int tournamentId,
                                      babyfoot::core::TournamentState& state,
                                      QString& error) {
    QSqlQuery query;
    query.prepare(QStringLiteral(R"(
          SELECT format, tournament_type, winning_score, prize_pool, status,
              champion, finalist, small_final_winner
        FROM tournaments WHERE id = :id
    )"));
    query.bindValue(QStringLiteral(":id"), tournamentId);
    if (!query.exec() || !query.next()) {
        error = query.lastError().text().isEmpty()
            ? QStringLiteral("Tournoi introuvable.") : query.lastError().text();
        return false;
    }
    state = {};
    state.id = tournamentId;
    state.format = query.value(1).toString() == QStringLiteral("free_for_all")
        ? 3 : query.value(0).toInt();
    state.winningScore = query.value(2).toInt();
    state.prizePool = query.value(3).toInt();
    state.complete = query.value(4).toString() == QStringLiteral("complete");
    state.champion = query.value(5).toInt();
    state.finalist = query.value(6).toInt();
    state.smallFinalWinner = query.value(7).toInt();

    query.prepare(QStringLiteral(R"(
        SELECT team_number, points, wins, losses, goals_for, goals_against
        FROM tournament_teams WHERE tournament_id = :id ORDER BY team_number
    )"));
    query.bindValue(QStringLiteral(":id"), tournamentId);
    if (!query.exec()) {
        error = query.lastError().text();
        return false;
    }
    while (query.next()) {
        state.teams.push_back({
            .number = query.value(0).toInt(),
            .points = query.value(1).toInt(),
            .wins = query.value(2).toInt(),
            .losses = query.value(3).toInt(),
            .goalsFor = query.value(4).toInt(),
            .goalsAgainst = query.value(5).toInt()
        });
    }

    query.prepare(QStringLiteral(R"(
        SELECT tp.team_number, p.id, p.pseudo, tp.stake
        FROM tournament_players tp
        JOIN players p ON p.id = tp.player_id
        WHERE tp.tournament_id = :id ORDER BY tp.team_number, tp.slot_number
    )"));
    query.bindValue(QStringLiteral(":id"), tournamentId);
    if (!query.exec()) {
        error = query.lastError().text();
        return false;
    }
    while (query.next()) {
        const int teamNumber = query.value(0).toInt();
        auto team = std::find_if(state.teams.begin(), state.teams.end(),
            [teamNumber](const auto& item) { return item.number == teamNumber; });
        if (team == state.teams.end()) {
            error = QStringLiteral("Équipe de tournoi incohérente.");
            return false;
        }
        team->players.push_back({
            .playerId = query.value(1).toInt(),
            .pseudo = query.value(2).toString(),
            .stake = query.value(3).toInt()
        });
    }

    query.prepare(QStringLiteral(R"(
         SELECT fixture_number, phase, team_a, team_a_partner, team_b,
             team_b_partner, score_a, score_b,
               winner_team, complete
        FROM tournament_matches WHERE tournament_id = :id ORDER BY fixture_number
    )"));
    query.bindValue(QStringLiteral(":id"), tournamentId);
    if (!query.exec()) {
        error = query.lastError().text();
        return false;
    }
    while (query.next()) {
        state.fixtures.push_back({
            .number = query.value(0).toInt(),
            .phase = query.value(1).toString(),
            .teamA = query.value(2).toInt(),
            .teamAPartner = query.value(3).toInt(),
            .teamB = query.value(4).toInt(),
            .teamBPartner = query.value(5).toInt(),
            .scoreA = query.value(6).toInt(),
            .scoreB = query.value(7).toInt(),
            .winnerTeam = query.value(8).toInt(),
            .complete = query.value(9).toBool()
        });
    }
    return true;
}

bool SqliteTournamentRepository::persist(
    const babyfoot::core::TournamentState& state, QString& error) {
    auto database = QSqlDatabase::database();
    if (!database.transaction()) {
        error = database.lastError().text();
        return false;
    }
    QSqlQuery query{database};
    for (const auto& team : state.teams) {
        if (!writeTeam(query, state.id, team, error)) {
            database.rollback();
            return false;
        }
    }
    for (const auto& fixture : state.fixtures) {
        if (!writeFixture(query, state.id, fixture, error)) {
            database.rollback();
            return false;
        }
    }

    query.prepare(QStringLiteral(R"(
        UPDATE tournaments SET status = :status, champion = :champion,
            finalist = :finalist, small_final_winner = :small_final_winner
        WHERE id = :id
    )"));
    query.bindValue(QStringLiteral(":status"),
                    state.complete ? QStringLiteral("complete") : QStringLiteral("active"));
    query.bindValue(QStringLiteral(":champion"), state.champion);
    query.bindValue(QStringLiteral(":finalist"), state.finalist);
    query.bindValue(QStringLiteral(":small_final_winner"), state.smallFinalWinner);
    query.bindValue(QStringLiteral(":id"), state.id);
    if (!query.exec()) {
        error = query.lastError().text();
        database.rollback();
        return false;
    }

    if (state.complete) {
        query.prepare(QStringLiteral(
            "SELECT payouts_applied FROM tournaments WHERE id = :id"));
        query.bindValue(QStringLiteral(":id"), state.id);
        if (!query.exec() || !query.next()) {
            error = query.lastError().text();
            database.rollback();
            return false;
        }
        if (!query.value(0).toBool()) {
            if (state.format == 3) {
                const auto ranked = babyfoot::core::TournamentService::standings(state);
                if (ranked.size() < 4) {
                    error = QStringLiteral("Classement incomplet pour les récompenses.");
                    database.rollback();
                    return false;
                }
                for (std::size_t place = 0; place < 4; ++place) {
                    const auto& player = ranked[place].players.front();
                    const int reward = place == 0 ? state.prizePool
                        : place == 1 ? player.stake * 2
                                     : player.stake;
                    query.prepare(QStringLiteral(
                        "UPDATE players SET mmr_ranked = mmr_ranked + :amount WHERE id = :id"));
                    query.bindValue(QStringLiteral(":amount"), reward);
                    query.bindValue(QStringLiteral(":id"), player.playerId);
                    if (!query.exec() || query.numRowsAffected() != 1) {
                        error = query.lastError().text();
                        database.rollback();
                        return false;
                    }
                }
            } else {
            const auto champion = std::find_if(state.teams.begin(), state.teams.end(),
                [&state](const auto& team) { return team.number == state.champion; });
            if (champion == state.teams.end() || champion->players.empty()) {
                error = QStringLiteral("Équipe gagnante introuvable pour les récompenses.");
                database.rollback();
                return false;
            }

            const int basePrize = state.prizePool / static_cast<int>(champion->players.size());
            int remainder = state.prizePool % static_cast<int>(champion->players.size());
            for (const auto& player : champion->players) {
                const int prize = basePrize + (remainder-- > 0 ? 1 : 0);
                query.prepare(QStringLiteral(
                    "UPDATE players SET mmr_ranked = mmr_ranked + :amount WHERE id = :id"));
                query.bindValue(QStringLiteral(":amount"), prize);
                query.bindValue(QStringLiteral(":id"), player.playerId);
                if (!query.exec() || query.numRowsAffected() != 1) {
                    error = query.lastError().text();
                    database.rollback();
                    return false;
                }
            }

            std::vector<int> refundedTeams{state.finalist};
            if (state.smallFinalWinner != 0) {
                refundedTeams.push_back(state.smallFinalWinner);
            }
            for (const int teamNumber : refundedTeams) {
                const auto team = std::find_if(state.teams.begin(), state.teams.end(),
                    [teamNumber](const auto& item) { return item.number == teamNumber; });
                if (team == state.teams.end()) {
                    error = QStringLiteral("Équipe à rembourser introuvable.");
                    database.rollback();
                    return false;
                }
                for (const auto& player : team->players) {
                    query.prepare(QStringLiteral(
                        "UPDATE players SET mmr_ranked = mmr_ranked + :amount WHERE id = :id"));
                    query.bindValue(QStringLiteral(":amount"), player.stake);
                    query.bindValue(QStringLiteral(":id"), player.playerId);
                    if (!query.exec() || query.numRowsAffected() != 1) {
                        error = query.lastError().text();
                        database.rollback();
                        return false;
                    }
                }
            }
            }
            query.prepare(QStringLiteral(
                "UPDATE tournaments SET payouts_applied = 1 WHERE id = :id"));
            query.bindValue(QStringLiteral(":id"), state.id);
            if (!query.exec()) {
                error = query.lastError().text();
                database.rollback();
                return false;
            }
        }
    }

    if (!database.commit()) {
        error = database.lastError().text();
        database.rollback();
        return false;
    }
    return true;
}

bool SqliteTournamentRepository::abandon(int tournamentId, QString& error) {
    auto database = QSqlDatabase::database();
    if (!database.transaction()) {
        error = database.lastError().text();
        return false;
    }

    QSqlQuery query{database};
    query.prepare(QStringLiteral(R"(
        SELECT status, payouts_applied
        FROM tournaments
        WHERE id = :id
    )"));
    query.bindValue(QStringLiteral(":id"), tournamentId);
    if (!query.exec() || !query.next()) {
        error = query.lastError().text().isEmpty()
            ? QStringLiteral("Tournoi introuvable.") : query.lastError().text();
        database.rollback();
        return false;
    }
    if (query.value(0).toString() != QStringLiteral("active") ||
        query.value(1).toBool()) {
        error = QStringLiteral("Ce tournoi n'est plus actif.");
        database.rollback();
        return false;
    }

    query.prepare(QStringLiteral(R"(
        SELECT player_id, stake
        FROM tournament_players
        WHERE tournament_id = :id
    )"));
    query.bindValue(QStringLiteral(":id"), tournamentId);
    if (!query.exec()) {
        error = query.lastError().text();
        database.rollback();
        return false;
    }
    std::vector<std::pair<int, int>> refunds;
    while (query.next()) {
        refunds.emplace_back(query.value(0).toInt(), query.value(1).toInt());
    }

    for (const auto& [playerId, stake] : refunds) {
        query.prepare(QStringLiteral(R"(
            UPDATE players
            SET mmr_ranked = mmr_ranked + :stake
            WHERE id = :player_id
        )"));
        query.bindValue(QStringLiteral(":stake"), stake);
        query.bindValue(QStringLiteral(":player_id"), playerId);
        if (!query.exec() || query.numRowsAffected() != 1) {
            error = query.lastError().text().isEmpty()
                ? QStringLiteral("Impossible de rembourser toutes les mises.")
                : query.lastError().text();
            database.rollback();
            return false;
        }
    }

    query.prepare(QStringLiteral(R"(
        UPDATE tournaments
        SET status = 'abandoned', payouts_applied = 1
        WHERE id = :id AND status = 'active' AND payouts_applied = 0
    )"));
    query.bindValue(QStringLiteral(":id"), tournamentId);
    if (!query.exec() || query.numRowsAffected() != 1) {
        error = query.lastError().text().isEmpty()
            ? QStringLiteral("Le tournoi n'a pas pu être quitté.")
            : query.lastError().text();
        database.rollback();
        return false;
    }

    if (!database.commit()) {
        error = database.lastError().text();
        database.rollback();
        return false;
    }
    return true;
}

} // namespace babyfoot::infra