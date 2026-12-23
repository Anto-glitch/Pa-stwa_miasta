#pragma once

#include <string>
#include <vector>
#include <mutex>

#include "../client_handler.hpp"

std::vector<std::string> collectAnswers(
    int clientId, std::string &accumulatedText, char randomLetter,
    const std::vector<std::string> &categories, Gamestate &gameState,
    bool &clientDisconnected);

void saveAnswers(std::vector<std::string> answers, const std::string &nickname,
                 std::vector<std::vector<std::string>> &messages,
                 std::mutex &messageMutex);
void playerLeftGame(int clientId, Gamestate &gameState);