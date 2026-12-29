#include "screens/common/cursor.hpp"
#include "screens/common/exit_button.hpp"
#include "screens/common/text.hpp"
#include "screens/election_screen.hpp"
#include "screens/game_screen.hpp"
#include "screens/generate_sprite.hpp"
#include "screens/results_screen.hpp"
#include "screens/screen.hpp"
#include "screens/start_screen.hpp"
#include "screens/waiting_room_screen.hpp"
#include "systems/network_client.hpp"
#include "systems/socket_connection.hpp"

#include <SFML/Graphics.hpp>
#include <SFML/Window.hpp>
#include <chrono>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

int main() {
  sf::RenderWindow window(sf::VideoMode({800, 600}), "Client Window");
  window.setPosition({500,200});
  
  vector<std::unique_ptr<sf::Texture>> commonTextures;
  vector<sf::Sprite> commonModules;
  const vector<Module> commonModuleFiles = {
      {"../assets/graphics/exitbutton.png", {660.f, 10.f}, {130.f, 65.f}},
  };
  if (!generateModuleSpritesFromFiles(commonModuleFiles, commonTextures,
                                      commonModules)) {
    std::cerr << "Failed to load exit button module." << std::endl;
    return 1;
  }
  const sf::Sprite &exitButton = commonModules[0];

  // Czcionka
  sf::Font font = createFont();

  // Siec i stan gry
  int socket_id = -1;
  NetworkClient netClient;
  GameState currentState = GameState::START_SCREEN;

  AppContext ctx{window, font, socket_id, netClient, currentState};

  // Ekrany gry
  map<GameState, std::unique_ptr<Screen>> screens;
  screens[GameState::START_SCREEN] = std::make_unique<StartScreen>(font);
  screens[GameState::WAITING_ROOM] = std::make_unique<WaitingRoomScreen>();
  screens[GameState::GAME] = std::make_unique<GameScreen>(font);
  screens[GameState::ELECTION] = std::make_unique<ElectionScreen>(font);
  screens[GameState::RESULTS] = std::make_unique<ResultsScreen>(font);

  for (const auto &[state, screen] : screens) {
    if (!screen->isLoaded()) {
      std::cerr << "Failed to load screen resources." << std::endl;
      return 1;
    }
  }

  auto getActiveScreen = [&](GameState state) -> Screen * {
    if (state == GameState::WAITING_ROOM_READY) {
      return screens.at(GameState::WAITING_ROOM).get();
    }
    return screens.at(state).get();
  };

  // Kursory
  auto arrowCursor = sf::Cursor::createFromSystem(sf::Cursor::Type::Arrow);
  auto handCursor = sf::Cursor::createFromSystem(sf::Cursor::Type::Hand);
  auto textCursor = sf::Cursor::createFromSystem(sf::Cursor::Type::Text);
  if (!textCursor) {
    std::cerr << "Failed to load text cursor." << std::endl;
  }
  window.setMouseCursorVisible(true);
  window.setMouseCursor(*arrowCursor);

  CursorType currentCursor = CursorType::Arrow;
  GameState previousState = currentState;

  auto syncScreenTransition = [&]() {
    if (currentState != previousState) {
      Screen *prevScreen = getActiveScreen(previousState);
      Screen *nextScreen = getActiveScreen(currentState);
      previousState = currentState;
      if (nextScreen != prevScreen && nextScreen != nullptr) {
        nextScreen->onEnter(ctx);
      }
    }
  };

  string serverMsg = "";
  while (window.isOpen()) {
    // 1. Odbior wiadomosci z serwera
    while (netClient.pollMessage(serverMsg)) {
      std::cout << "Odebrano z serwera: " << serverMsg << std::endl;
      //trzeba przemyślec co się dzieje po tym jak zawodnik wychodzi z gry
      if (serverMsg == "EXIT" || serverMsg == "RESULTS") {
        ctx.timerStarted = false;
        currentState = GameState::RESULTS;
      } else if (serverMsg == "START") {
        ctx.timerStarted = false;
        ctx.categories.clear();
        ctx.allAnswers.clear();
        ctx.answersReceived = false;
        ctx.ranking.clear();
        ctx.rankingReceived = false;
        currentState = GameState::GAME;
      } else if (serverMsg.rfind("CATEGORIES ", 0) == 0) {
        ctx.categories.clear();
        std::stringstream ss(serverMsg.substr(11));
        std::string token;
        while (std::getline(ss, token, '|')) {
          if (!token.empty()) {
            ctx.categories.push_back(token);
          }
        }
      } else if (serverMsg == "TIME") {
        ctx.timerStarted = true;
        ctx.timerStartTime = std::chrono::steady_clock::now();
      } else if (serverMsg == "ANSWERS_START") {
        ctx.allAnswers.clear();
        ctx.answersReceived = false;
      } else if (serverMsg.rfind("ANSWER ", 0) == 0) {
        std::stringstream ss(serverMsg.substr(7));
        std::string token;
        PlayerAnswers playerAnswers;
        bool isFirst = true;
        while (std::getline(ss, token, '|')) {
          if (isFirst) {
            playerAnswers.nickname = token;
            isFirst = false;
          } else {
            playerAnswers.answers.push_back(token);
          }
        }
        if (!playerAnswers.nickname.empty()) {
          ctx.allAnswers.push_back(std::move(playerAnswers));
        }
      } else if (serverMsg == "ANSWERS_END") {
        ctx.answersReceived = true;
        currentState = GameState::ELECTION;
        std::cout << "Odebrano wszystkie odpowiedzi (" << ctx.allAnswers.size()
                  << " graczy):" << std::endl;
                  
      } else if (serverMsg == "RANKING_START") {
        ctx.ranking.clear();
        ctx.rankingReceived = false;
      } else if (serverMsg.rfind("RANK ", 0) == 0) {
        // Punkty sa po ostatnim '|', wiec nick moze zawierac ten znak
        const std::string entry = serverMsg.substr(5);
        const std::size_t separator = entry.rfind('|');
        if (separator != std::string::npos) {
          ctx.ranking.push_back(
              {entry.substr(0, separator), entry.substr(separator + 1)});
        }
      } else if (serverMsg == "RANKING_END") {
        ctx.rankingReceived = true;
      } else if (serverMsg.rfind("LETTER ", 0) == 0 && serverMsg.size() == 8) {
        ctx.gameLetter = serverMsg.back();
      } else {
        ctx.currentPrompt = serverMsg;
        
      }

      syncScreenTransition();
      getActiveScreen(currentState)->handleServerMessage(serverMsg, ctx);
      syncScreenTransition();
    }

    // 2. Obsluga zdarzen okna i aktywnego ekranu
    while (const std::optional event = window.pollEvent()) {
      if (event->is<sf::Event::Closed>()) {
        window.close();
        continue;
      }

      if (const auto *mouseEvent =
              event->getIf<sf::Event::MouseButtonPressed>()) {
        if (mouseEvent->button == sf::Mouse::Button::Left) {
          if (handleExitButton(*event, window, exitButton, socket_id,
                               currentState == GameState::START_SCREEN)) {
            if (currentState != GameState::START_SCREEN) {
              currentState = GameState::START_SCREEN;
              ctx.playerNicknames.clear();
              ctx.categories.clear();
              ctx.allAnswers.clear();
              ctx.answersReceived = false;
              ctx.ranking.clear();
              ctx.rankingReceived = false;
              ctx.gameLetter = '\0';
              ctx.currentPrompt.clear();
              ctx.timerStarted = false;
              syncScreenTransition();
            }
            continue;
          }
        }
      }

      getActiveScreen(currentState)->handleEvent(*event, ctx);
      syncScreenTransition();
    }

    // 3. Aktualizacja stanu i kursora
    Screen *activeScreen = getActiveScreen(currentState);
    activeScreen->update(ctx);


    //tu do aktywnych przycisków dodajemy jeszcze exit button
    vector<const sf::Sprite *> activeButtons =
        activeScreen->getActiveButtons(ctx);
    activeButtons.push_back(&exitButton);

    handleCursorInteractions(window, activeButtons,
                             activeScreen->getActiveTextBox(ctx), *arrowCursor,
                             *handCursor, *textCursor, currentCursor);

    // 4. Rysowanie aktywnego ekranu + wspolnego przycisku wyjscia
    window.clear(sf::Color::Black);
    activeScreen->draw(window);
    window.draw(exitButton);
    window.display();
  }

  disconnect_connection(socket_id);
  return 0;
}
