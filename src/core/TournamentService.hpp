#pragma once

#include <algorithm>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include <QString>

#include "core/Rank.h"

namespace babyfoot::core {

struct TournamentPlayer {
    int playerId = 0;
    QString pseudo;
    int stake = 50;
};

struct TournamentTeam {
    int number = 0;
    std::vector<TournamentPlayer> players;
    int points = 0;
    int wins = 0;
    int losses = 0;
    int goalsFor = 0;
    int goalsAgainst = 0;
};

struct TournamentFixture {
    int number = 0;
    QString phase;
    int teamA = 0;
    int teamB = 0;
    int scoreA = 0;
    int scoreB = 0;
    int winnerTeam = 0;
    bool complete = false;
};

struct TournamentState {
    int id = 0;
    int format = 1;
    int winningScore = 5;
    int prizePool = 0;
    bool complete = false;
    int champion = 0;
    int finalist = 0;
    int smallFinalWinner = 0;
    std::vector<TournamentTeam> teams;
    std::vector<TournamentFixture> fixtures;
};

class ITournamentRepository {
public:
    virtual ~ITournamentRepository() = default;
    virtual bool initialize() = 0;
    virtual bool create(TournamentState& state, QString& error) = 0;
    virtual bool load(int tournamentId, TournamentState& state, QString& error) = 0;
    virtual bool persist(const TournamentState& state, QString& error) = 0;
    virtual bool abandon(int tournamentId, QString& error) = 0;
};

class TournamentService final {
public:
    static int minimumStakeForMmr(int mmr) {
        switch (rankFromMMR(mmr).rank) {
        case Rank::Bronze: return 10;
        case Rank::Argent: return 20;
        case Rank::Or: return 30;
        case Rank::Platine: return 50;
        case Rank::Diamant: return 150;
        case Rank::GuepardSupreme: return 500;
        }
        return 10;
    }

    explicit TournamentService(ITournamentRepository& repository)
        : repository_{repository} {}

    bool initialize() { return repository_.initialize(); }

    std::optional<TournamentState> start(int format, int winningScore,
                                         std::vector<TournamentTeam> teams,
                                         QString& error) {
        auto state = create(format, winningScore, std::move(teams), error);
        if (!state || !repository_.create(*state, error)) {
            return std::nullopt;
        }
        return state;
    }

    std::optional<TournamentState> record(int tournamentId, int fixtureNumber,
                                          int scoreA, int scoreB,
                                          QString& error) {
        TournamentState state;
        if (!repository_.load(tournamentId, state, error) ||
            !recordResult(state, fixtureNumber, scoreA, scoreB, error) ||
            !repository_.persist(state, error)) {
            return std::nullopt;
        }
        return state;
    }

    bool abandon(int tournamentId, QString& error) {
        return repository_.abandon(tournamentId, error);
    }

    static std::optional<TournamentState> create(
        int format, int winningScore,
        std::vector<TournamentTeam> teams, QString& error) {
        if (format != 1 && format != 2) {
            error = QStringLiteral("Format de tournoi invalide.");
            return std::nullopt;
        }
        if (winningScore != 3 && winningScore != 5) {
            error = QStringLiteral("Les matchs de tournoi se jouent en 3 ou 5 buts.");
            return std::nullopt;
        }
        if (teams.size() < 2) {
            error = QStringLiteral("Le tournoi doit avoir au minimum deux équipes.");
            return std::nullopt;
        }

        const std::size_t playersPerTeam = static_cast<std::size_t>(format);
        std::set<QString> selectedPlayers;
        TournamentState state;
        state.format = format;
        state.winningScore = winningScore;
        state.teams = std::move(teams);
        for (std::size_t index = 0; index < state.teams.size(); ++index) {
            auto& team = state.teams[index];
            team.number = static_cast<int>(index + 1);
            if (team.players.size() != playersPerTeam) {
                error = format == 1
                    ? QStringLiteral("Chaque équipe simple doit contenir un joueur.")
                    : QStringLiteral("Chaque équipe double doit contenir deux joueurs.");
                return std::nullopt;
            }
            for (const auto& player : team.players) {
                if (player.pseudo.trimmed().isEmpty() ||
                    !selectedPlayers.insert(player.pseudo).second) {
                    error = QStringLiteral("Chaque joueur doit être sélectionné une seule fois.");
                    return std::nullopt;
                }
                if (player.stake < 10) {
                    error = QStringLiteral("La mise minimale est de 10 MMR par joueur.");
                    return std::nullopt;
                }
                state.prizePool += player.stake;
            }
        }

        for (int teamA = 1; teamA <= static_cast<int>(state.teams.size()); ++teamA) {
            for (int teamB = teamA + 1;
                 teamB <= static_cast<int>(state.teams.size()); ++teamB) {
                state.fixtures.push_back({
                    .number = static_cast<int>(state.fixtures.size() + 1),
                    .phase = QStringLiteral("Poules"),
                    .teamA = teamA,
                    .teamB = teamB
                });
            }
        }
        return state;
    }

    static std::vector<TournamentTeam> standings(const TournamentState& state) {
        auto ranked = state.teams;
        std::sort(ranked.begin(), ranked.end(), [](const auto& left, const auto& right) {
            if (left.points != right.points) return left.points > right.points;
            if (left.wins != right.wins) return left.wins > right.wins;
            const int leftDifference = left.goalsFor - left.goalsAgainst;
            const int rightDifference = right.goalsFor - right.goalsAgainst;
            if (leftDifference != rightDifference) return leftDifference > rightDifference;
            if (left.goalsFor != right.goalsFor) return left.goalsFor > right.goalsFor;
            return left.number < right.number;
        });
        return ranked;
    }

    static bool recordResult(TournamentState& state, int fixtureNumber,
                             int scoreA, int scoreB, QString& error) {
        if (state.complete || scoreA < 0 || scoreB < 0 || scoreA > 5 || scoreB > 5) {
            error = QStringLiteral("Résultat de match invalide.");
            return false;
        }
        auto fixture = std::find_if(state.fixtures.begin(), state.fixtures.end(),
            [fixtureNumber](const auto& item) { return item.number == fixtureNumber; });
        if (fixture == state.fixtures.end() || fixture->complete) {
            error = QStringLiteral("Ce match de tournoi est introuvable ou déjà terminé.");
            return false;
        }
        const auto next = std::find_if(state.fixtures.begin(), state.fixtures.end(),
            [](const auto& item) { return !item.complete; });
        if (next != fixture) {
            error = QStringLiteral("Les matchs doivent être joués dans l'ordre du tableau.");
            return false;
        }
        if (scoreA == scoreB) {
            error = QStringLiteral("Un match de tournoi doit avoir un vainqueur.");
            return false;
        }
        if (std::max(scoreA, scoreB) != state.winningScore) {
            error = QStringLiteral("Le score doit atteindre %1 buts.").arg(state.winningScore);
            return false;
        }

        fixture->scoreA = scoreA;
        fixture->scoreB = scoreB;
        fixture->winnerTeam = scoreA > scoreB ? fixture->teamA : fixture->teamB;
        fixture->complete = true;

        if (fixture->phase == QStringLiteral("Poules")) {
            auto& teamA = teamFor(state, fixture->teamA);
            auto& teamB = teamFor(state, fixture->teamB);
            teamA.goalsFor += scoreA;
            teamA.goalsAgainst += scoreB;
            teamB.goalsFor += scoreB;
            teamB.goalsAgainst += scoreA;
            auto& winner = fixture->winnerTeam == teamA.number ? teamA : teamB;
            auto& loser = fixture->winnerTeam == teamA.number ? teamB : teamA;
            winner.points += 3;
            ++winner.wins;
            ++loser.losses;
            if (allComplete(state, QStringLiteral("Poules"))) {
                addPlayoffs(state);
            }
        } else {
            advancePlayoffs(state);
        }
        return true;
    }

private:
    static TournamentTeam& teamFor(TournamentState& state, int number) {
        return *std::find_if(state.teams.begin(), state.teams.end(),
            [number](const auto& team) { return team.number == number; });
    }

    static bool allComplete(const TournamentState& state, const QString& phase) {
        bool found = false;
        for (const auto& fixture : state.fixtures) {
            if (fixture.phase == phase) {
                found = true;
                if (!fixture.complete) return false;
            }
        }
        return found;
    }

    static bool hasPhase(const TournamentState& state, const QString& phase) {
        return std::any_of(state.fixtures.begin(), state.fixtures.end(),
            [&phase](const auto& fixture) { return fixture.phase == phase; });
    }

    static void appendFixture(TournamentState& state, const QString& phase,
                              int teamA, int teamB) {
        state.fixtures.push_back({
            .number = static_cast<int>(state.fixtures.size() + 1),
            .phase = phase,
            .teamA = teamA,
            .teamB = teamB
        });
    }

    static void addPlayoffs(TournamentState& state) {
        const auto ranked = standings(state);
        if (ranked.size() < 4) {
            appendFixture(state, QStringLiteral("Finale"), ranked[0].number, ranked[1].number);
            return;
        }
        appendFixture(state, QStringLiteral("Demi-finale"), ranked[0].number, ranked[3].number);
        appendFixture(state, QStringLiteral("Demi-finale"), ranked[1].number, ranked[2].number);
    }

    static void advancePlayoffs(TournamentState& state) {
        if (allComplete(state, QStringLiteral("Demi-finale")) &&
            !hasPhase(state, QStringLiteral("Finale"))) {
            const auto first = std::find_if(state.fixtures.begin(), state.fixtures.end(),
                [](const auto& fixture) { return fixture.phase == QStringLiteral("Demi-finale"); });
            const auto second = std::find_if(first + 1, state.fixtures.end(),
                [](const auto& fixture) { return fixture.phase == QStringLiteral("Demi-finale"); });
            const int firstLoser = first->winnerTeam == first->teamA ? first->teamB : first->teamA;
            const int secondLoser = second->winnerTeam == second->teamA ? second->teamB : second->teamA;
            const int firstWinner = first->winnerTeam;
            const int secondWinner = second->winnerTeam;
            appendFixture(state, QStringLiteral("Petite finale"), firstLoser, secondLoser);
            appendFixture(state, QStringLiteral("Finale"), firstWinner, secondWinner);
            return;
        }

        if (allComplete(state, QStringLiteral("Finale")) &&
            (state.teams.size() < 4 || allComplete(state, QStringLiteral("Petite finale")))) {
            const auto final = std::find_if(state.fixtures.begin(), state.fixtures.end(),
                [](const auto& fixture) { return fixture.phase == QStringLiteral("Finale"); });
            state.champion = final->winnerTeam;
            state.finalist = final->winnerTeam == final->teamA ? final->teamB : final->teamA;
            if (state.teams.size() >= 4) {
                const auto smallFinal = std::find_if(state.fixtures.begin(), state.fixtures.end(),
                    [](const auto& fixture) { return fixture.phase == QStringLiteral("Petite finale"); });
                state.smallFinalWinner = smallFinal->winnerTeam;
            }
            state.complete = true;
        }
    }

    ITournamentRepository& repository_;
};

} // namespace babyfoot::core