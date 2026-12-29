#include "answer_handler.hpp"

#include <cstdio>
#include <iostream>
#include <poll.h>
#include <algorithm>

#include "../io/read_line.hpp"
#include "../../systems/socket_message.hpp"
#include "../../utils/utils.hpp"

std::vector<std::string> collectAnswers(
    int clientId, std::string &accumulatedText, char randomLetter,
    const std::vector<std::string> &categories, Gamestate &gameState,
    bool &clientDisconnected) {
  std::vector<std::string> answers;
  std::size_t categoryIndex = 0;
  clientDisconnected = false;

  const auto votingStarted = [&gameState] {
    std::lock_guard<std::mutex> lock(gameState.m);
    return gameState.roundState == RoundState::VOTING;
  };

  if (categories.empty()) {
    return answers;
  }

  pollfd pollDescriptor{clientId, POLLIN, 0};
  bool promptSent = false;

  while (categoryIndex < categories.size()) {
    if (votingStarted()) {
      break;
    }

    if (!promptSent) {
      const std::string prompt =
          "Podaj " + categories[categoryIndex] +
          " (kazde zatwierdz enterem):\n";
      if (!write_to_socket(clientId, prompt)) {
        clientDisconnected = true;
        break;
      }
      promptSent = true;
    }

    if (accumulatedText.find('\n') == std::string::npos) {
      pollDescriptor.revents = 0;
      const int pollResult = poll(&pollDescriptor, 1, 100);
      if (pollResult < 0) {
        perror("Poll failed");
        clientDisconnected = true;
        break;
      }
      if (pollResult == 0) {
        continue;
      }
      if (pollDescriptor.revents & (POLLHUP | POLLERR | POLLNVAL)) {
        clientDisconnected = true;
        break;
      }
      if (!(pollDescriptor.revents & POLLIN)) {
        continue;
      }
    }

    std::string line;
    const ReadStatus status =
        readLineFromSocket(clientId, accumulatedText, line, 1);
    if (status == ReadStatus::ERROR ||
        (status == ReadStatus::SUCCESS && line == "EXIT")) {
      clientDisconnected = true;
      break;
    }
    if (status != ReadStatus::SUCCESS) {
      continue;
    }
    if (votingStarted()) {
      break;
    }

    line = capitalize(line);
    if (line.empty() || line[0] != randomLetter) {
      promptSent = false;
      continue;
    }

    answers.push_back(line);
    ++categoryIndex;
    promptSent = false;
  }

  if (!clientDisconnected) {
    if (!write_to_socket(clientId, "RESULTS\n")) {
      clientDisconnected = true;
    }
  }
  return answers;
}

void playerLeftGame(int clientId, Gamestate &gameState) {
  std::lock_guard<std::mutex> lock(gameState.m);
      gameState.players.erase(
          std::remove_if(gameState.players.begin(), gameState.players.end(),
                         [clientId](const Player &player) {
                           return player.socket_id == clientId;
                         }),
          gameState.players.end());
}

void saveAnswers(std::vector<std::string> answers, const std::string &nickname,
                 std::vector<std::vector<std::string>> &messages,
                 std::mutex &messageMutex) {
  if (answers.empty()) {
    return;
  }

  std::lock_guard<std::mutex> lock(messageMutex);
  answers.insert(answers.begin(), nickname);
  messages.push_back(answers);

  std::cout << "Ilosc zatwierdzonych pakietow odpowiedzi: " << messages.size()
            << std::endl;
  std::cout << "Zestawienie odpowiedzi wszystkich graczy: " << std::endl;
  display_answers(messages);
}
