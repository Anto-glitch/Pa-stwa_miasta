#include "utils/utils.hpp"
#include "systems/server_connection.hpp"
#include "systems/socket_message.hpp"
#include "handlers/client_handler.hpp"
#include "handlers/voting/voting_handler.hpp"


#include <cstddef>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <errno.h>
#include <iostream>
#include <mutex>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>
#include <algorithm>
#include <chrono>
#include <poll.h>

using namespace std;

int main(void) {
  signal(SIGPIPE, SIG_IGN);

  // wpisz wszystkie kategorie
  vector<string> categories = {"IMIE", "NAZWISKO", "MIASTO", "ROSLINA"};

  int serverId = create_server_socket(3333);
  if (serverId == -1) {
    return 1;
  }

  Gamestate gameState;
  gameState.roundState = RoundState::WAITING_FOR_PLAYERS;
  gameState.random_letter = '\0';
  gameState.timerStarted = false;
  gameState.answersSent = false;

  gameState.players = vector<Player>();

  vector<vector<string>> messages;
  mutex message_mutex;

  VoteMap voteScores;
  mutex vote_mutex;

  vector<int> clientIds;

  pollfd pfds[1];
  pfds[0].fd = serverId;
  pfds[0].events = POLLIN;

  bool isCountingDown = false;
  chrono::steady_clock::time_point countdownStart;
  int lastPrintedSecond = -1;
  constexpr int COUNTDOWN_SECONDS = 5;

  bool isGameTimerActive = false;
  chrono::steady_clock::time_point gameTimerStart;
  int lastPrintedGameSecond = -1;
  constexpr int GAME_TIMER_SECONDS = 30;
  constexpr int VOTING_TIMER_SECONDS = 30;
  // Klient sam wysyla glosy po 30 s, wiec serwer czeka chwile dluzej, aby zdazyly
  // dotrzec
  constexpr int VOTING_GRACE_SECONDS = 2;

  while (true) {

    int poll_result = poll(pfds, 1, 100);
    if(poll_result < 0) {    //if poll fails
      perror("Poll failed");
      break;
    }
    else if(poll_result == 1) { //if there is a new connection
      
    int clientId = accept_client(serverId);
    if (clientId == -1) {
      continue;
    }
    clientIds.push_back(clientId);
    thread t1(handleClient, clientId, ref(messages), ref(message_mutex),
              ref(voteScores), ref(vote_mutex), ref(gameState), categories);
    t1.detach();
    } 
    
    //=================  Obsługa waitingroom'u - zmiana RoundState na GAME  =================

    //WAITING ROOM WITH COUNTING READY PLAYERS 
    //TODO PUT ALL THIS INTO SEPARATE FUNCT
    unique_lock<mutex> lock(gameState.m);
    if (gameState.roundState == RoundState::WAITING_FOR_PLAYERS) {
      const size_t totalPlayers = gameState.players.size();
      const size_t readyPlayers = static_cast<size_t>(
          count_if(gameState.players.begin(), gameState.players.end(),
                   [](const Player &p) { return p.ready; }));
      const bool hasMajority =
          (totalPlayers >= 2 && readyPlayers * 2 > totalPlayers);

      if (hasMajority) {
        if (!isCountingDown) {
          isCountingDown = true;
          countdownStart = chrono::steady_clock::now();
          lastPrintedSecond = COUNTDOWN_SECONDS + 1;
          cout << "Rozpoczynanie odliczania do startu gry..." << endl;
        }

        const auto elapsed = chrono::duration_cast<chrono::seconds>(
                                 chrono::steady_clock::now() - countdownStart)
                                 .count();
        const int remaining = COUNTDOWN_SECONDS - static_cast<int>(elapsed);

        if (remaining > 0) {
          if (remaining < lastPrintedSecond) {
            cout << remaining << "..." << endl;
            lastPrintedSecond = remaining;
          }
        } else {
          char next_letter;
          do {
            next_letter = generateRandomChar();
          } while (next_letter == gameState.random_letter);
          gameState.random_letter = next_letter;
          cout << "Wylosowana litera: " << gameState.random_letter << endl;
          cout << "Gra rozpoczeta!" << endl;
          gameState.roundState = RoundState::GAME;
          isCountingDown = false;
          lastPrintedSecond = -1;
        }
      } else if (isCountingDown) {
        isCountingDown = false;
        lastPrintedSecond = -1;
        cout << "Odliczanie przerwane - brak wiekszosci gotowych graczy!"
             << endl;
      }
      continue;
    }
    //=======================================================================================

    // Jesli wszyscy gracze opuscili runde w trakcie GAME lub VOTING -> reset
    if ((gameState.roundState == RoundState::GAME ||
         gameState.roundState == RoundState::VOTING) &&
        gameState.players.empty()) {
      {
        lock_guard<mutex> msgLock(message_mutex);
        lock_guard<mutex> voteLock(vote_mutex);
        if (!messages.empty()) {
          display_answers(messages);
        }
        messages.clear();
        voteScores.clear();
      }
      gameState.roundState = RoundState::WAITING_FOR_PLAYERS;
      gameState.timerStarted = false;
      gameState.answersSent = false;
      isGameTimerActive = false;
      lastPrintedGameSecond = -1;
      cout << "Wszyscy gracze opuscili runde. Powrot do poczekalni." << endl;
      continue;
    }

    if (gameState.roundState == RoundState::GAME &&
        !gameState.players.empty()) {
      const bool allSubmitted = all_of(
          gameState.players.begin(), gameState.players.end(),
          [](const Player &player) { return player.answersSubmitted; });
      const bool anySubmitted = any_of(
          gameState.players.begin(), gameState.players.end(),
          [](const Player &player) { return player.answersSubmitted; });

      if (allSubmitted) {
        gameState.roundState = RoundState::VOTING;
        gameState.timerStarted = false;
        isGameTimerActive = false;
        lastPrintedGameSecond = -1;
      } else if (anySubmitted) {
        if (!isGameTimerActive) {
          isGameTimerActive = true;
          gameState.timerStarted = true;
          gameTimerStart = chrono::steady_clock::now();
          lastPrintedGameSecond = GAME_TIMER_SECONDS + 1;
          cout << "Pierwszy gracz zakonczyl! Pozostalo 30 sekund..." << endl;
        }

        for (Player &player : gameState.players) {
          if (!player.disconnected && player.gameStarted &&
              !player.timeNotified && !player.answersSubmitted) {
            write_to_socket(player.socket_id, "TIME\n");
            player.timeNotified = true;
          }
        }

        const auto elapsed = chrono::duration_cast<chrono::seconds>(
                                 chrono::steady_clock::now() - gameTimerStart)
                                 .count();
        const int remaining = GAME_TIMER_SECONDS - static_cast<int>(elapsed);

        if (remaining > 0) {
          if (remaining < lastPrintedGameSecond) {
            cout << remaining << "..." << endl;
            lastPrintedGameSecond = remaining;
          }
        } else {
          cout << "Czas minal! Przejscie do glosowania." << endl;
          gameState.roundState = RoundState::VOTING;
          gameState.timerStarted = false;
          isGameTimerActive = false;
          lastPrintedGameSecond = -1;
        }
      }
    }
    if (gameState.roundState == RoundState::VOTING &&
        !gameState.players.empty()) {
      // Gracze, ktorzy dolaczyli juz po rundzie, czekaja na nastepna
      const bool allAnswersSubmitted = all_of(
          gameState.players.begin(), gameState.players.end(),
          [](const Player &player) {
            return player.answersSubmitted || !player.inRound;
          });

      // 1. Rozeslanie odpowiedzi do wszystkich graczy (jednorazowo)
      if (!gameState.answersSent && allAnswersSubmitted) {
        lock_guard<mutex> msgLock(message_mutex);
        lock_guard<mutex> voteLock(vote_mutex);
        voteScores.clear();
        display_answers(messages);

        for (const Player &player : gameState.players) {
          if (player.disconnected || !player.inRound) {
            continue;
          }
          write_to_socket(player.socket_id, "ANSWERS_START\n");
          for (const vector<string> &entry : messages) {
            if (entry.empty()) {
              continue;
            }
            string payload = "ANSWER ";
            for (size_t i = 0; i < entry.size(); ++i) {
              if (i > 0) {
                payload += '|';
              }
              payload += entry[i];
            }
            payload += '\n';
            write_to_socket(player.socket_id, payload);
          }
          write_to_socket(player.socket_id, "ANSWERS_END\n");
        }
        gameState.votingDeadline =
            chrono::steady_clock::now() +
            chrono::seconds(VOTING_TIMER_SECONDS + VOTING_GRACE_SECONDS);
        gameState.answersSent = true;
        cout << "Wyslano odpowiedzi do glosowania. Oczekiwanie na oceny graczy..."
             << endl;
      }

      // 2. Po zebraniu glosow od wszystkich graczy: oblicz ranking i zakoncz runde
      const bool allVotesSubmitted = all_of(
          gameState.players.begin(), gameState.players.end(),
          [](const Player &player) {
            return player.votesSubmitted || !player.answersSubmitted ||
                   player.disconnected;
          });

      if (gameState.answersSent && allVotesSubmitted) {
        string rankingPayload = "RANKING_START\n";
        {
          lock_guard<mutex> msgLock(message_mutex);
          lock_guard<mutex> voteLock(vote_mutex);
          const vector<RankingEntry> ranking = calculateAndDisplayRanking(
              messages, voteScores, gameState.players, categories);
          for (const RankingEntry &entry : ranking) {
            rankingPayload += "RANK " + entry.nickname + "|" +
                              to_string(entry.points) + "\n";
          }
          messages.clear();
          voteScores.clear();
        }

        rankingPayload += "RANKING_END\n";

        for (const Player &player : gameState.players) {
          if (!player.disconnected && player.answersSubmitted) {
          write_to_socket(player.socket_id, rankingPayload);
          write_to_socket(player.socket_id, "RESULTS\n");
          close_socket(player.socket_id);
          }
        }

        gameState.players.erase(
            remove_if(gameState.players.begin(), gameState.players.end(),
                      [](const Player &player) {
                        return player.answersSubmitted || player.votesSubmitted;
                      }),
            gameState.players.end());

        gameState.roundState = RoundState::WAITING_FOR_PLAYERS;
        gameState.timerStarted = false;
        gameState.answersSent = false;
        isGameTimerActive = false;
        lastPrintedGameSecond = -1;
        gameState.defaultNicknameNumber = 1;
      }
    }
  }
  close_socket(serverId);

  return 0;
}
