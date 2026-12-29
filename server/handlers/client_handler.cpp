#include "client_handler.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <iostream>
#include <poll.h>
#include <sys/socket.h>
#include <thread>

#include "../systems/server_connection.hpp"
#include "../systems/socket_message.hpp"
#include "answers/answer_handler.hpp"
#include "io/read_line.hpp"
#include "players/player_registry.hpp"
#include "voting/voting_handler.hpp"
#include "waiting_room/waiting_room.hpp"

using namespace std;

namespace {

void preservePlayerAfterDisconnect(int clientId, bool hasAnswers,
                                   Gamestate &gameState) {
  if (!hasAnswers) {
    removePlayer(clientId, gameState);
    return;
  }

  lock_guard<mutex> lock(gameState.m);
  for (Player &player : gameState.players) {
    if (player.socket_id == clientId) {
      player.answersSubmitted = true;
      player.disconnected = true;
      player.socket_id = -1;
      return;
    }
  }
}

} // namespace

void handleClient(int clientId, vector<vector<string>> &messages,
                  mutex &message_mutex, map<string, vector<int>> &voteScores,
                  mutex &vote_mutex, Gamestate &gameState,
                  vector<string> categories) {
  write_to_socket(clientId, "CHECK\n");

  string accumulated_text;
  string nickname;

  while (true) {
    if (readLineFromSocket(clientId, accumulated_text, nickname) !=
        ReadStatus::SUCCESS) {
      close_socket(clientId);
      return;
    }

    if (registerPlayer(clientId, nickname, gameState)) {
      write_to_socket(clientId, "OK" + nickname + "\n");
      break;
    }
  }
  // gracz wyszedł / rozłączł się / wystąpił błąd, pod spodem funkcja czeka na RoundState::GAME
  if (!waitForGameStart(clientId, accumulated_text, gameState)) {
    removePlayer(clientId, gameState);
    close_socket(clientId);
    return;
  }

  //=================  wysłanie początkowych informacji  =================
  write_to_socket(clientId, "START\n");
  write_to_socket(clientId,
                  "LETTER " + string(1, gameState.random_letter) + "\n");

  string categoriesMsg = "CATEGORIES ";
  for (size_t i = 0; i < categories.size(); ++i) {
    if (i > 0) {
      categoriesMsg += '|';
    }
    categoriesMsg += categories[i];
  }
  categoriesMsg += '\n';
  write_to_socket(clientId, categoriesMsg);

  //======================================================================

  bool sendTime = false;
  {
    lock_guard<mutex> lock(gameState.m);
    for (Player &player : gameState.players) {
      if (player.socket_id == clientId) {
        player.gameStarted = true;
        if (gameState.timerStarted && !player.timeNotified) {
          player.timeNotified = true;
          sendTime = true;
        }
        break;
      }
    }
  }
  if (sendTime) {
    write_to_socket(clientId, "TIME\n");
  }

  bool clientDisconnected = false;
  auto start = chrono::steady_clock::now();
  vector<string> answers =
      collectAnswers(clientId, accumulated_text, gameState.random_letter,
                     categories, gameState, clientDisconnected);
  auto end = chrono::steady_clock::now();
  chrono::duration<double> elapsed_seconds = end - start;
  const bool hasAnswers = !answers.empty();
  {
    lock_guard<mutex> lock(gameState.m);
    for (Player &player : gameState.players) {
      if (player.socket_id == clientId) {
        player.answerTime = elapsed_seconds.count();
        break;
      }
    }
  }
  saveAnswers(move(answers), nickname, messages, message_mutex);

  // gracz się rozłączył w trakcie gry
  if (clientDisconnected) {
    cout << "Gracz " << nickname << " rozlaczyl sie w trakcie gry." << endl;
    preservePlayerAfterDisconnect(clientId, hasAnswers, gameState);
    close_socket(clientId);
    return;
  }

  //oznacznie, iż każdy gracz zatwierdził wszystkie odpowiedzi do tego czasu
  {
    lock_guard<mutex> lock(gameState.m);
    for (Player &player : gameState.players) {
      if (player.socket_id == clientId) {
        player.answersSubmitted = true;
        break;
      }
    }
  }

  //==============================  Oczekiwanie na rozpoczącie głosowania  ==============================
  pollfd waitPoll{clientId, POLLIN, 0};
  while (true) {
    bool readyForVotes = false;
    {
      lock_guard<mutex> lock(gameState.m);
      if (gameState.roundState == RoundState::VOTING && gameState.answersSent) {
        readyForVotes = true;
      } else if (gameState.roundState == RoundState::WAITING_FOR_PLAYERS) {
        return;
      }
    }
    if (readyForVotes) {
      break;
    }

    waitPoll.revents = 0;
    const int pollResult = poll(&waitPoll, 1, 50);
    //zerwano połączenie / wystąpił błąd
    if (pollResult < 0 || (waitPoll.revents & (POLLHUP | POLLERR | POLLNVAL))) {
      clientDisconnected = true;
      break;
    }
    // gracz rozłączył się, co oanzacza recv zwracające 0 bajtów
    if (waitPoll.revents & POLLIN) {
      char peekByte = '\0';
      const ssize_t peekResult =
          recv(clientId, &peekByte, 1, MSG_PEEK | MSG_DONTWAIT);
      if (peekResult == 0 ||
          (peekResult < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
        clientDisconnected = true;
        break;
      }
    }
  }

  if (clientDisconnected) {
    cout << "Gracz " << nickname
         << " rozlaczyl sie przed rozpoczeciem glosowania." << endl;
    preservePlayerAfterDisconnect(clientId, true, gameState);
    close_socket(clientId);
    return;
  }
  //=====================================================================================================


  // funkcja sprawdza czy gracz rozłączył się przed wysłaniem informacji o końcu głowowania
  size_t maxVotes;
  {
    lock_guard<mutex> lock(message_mutex);
    maxVotes = calculateMaxVotesPerPlayer(messages);
  }
  const bool votesOk = collectVotes(clientId, accumulated_text, gameState,
                                    categories, maxVotes, voteScores,
                                    vote_mutex);
  if (!votesOk) {
    cout << "Gracz " << nickname << " rozlaczyl sie w trakcie glosowania."
         << endl;
    preservePlayerAfterDisconnect(clientId, true, gameState);
    close_socket(clientId);
    return;
  }

  {
    lock_guard<mutex> lock(gameState.m);
    for (Player &player : gameState.players) {
      if (player.socket_id == clientId) {
        player.votesSubmitted = true;
        break;
      }
    }
  }
}
