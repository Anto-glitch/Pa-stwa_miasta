#pragma once

#include "generate_sprite.hpp"
#include "screen.hpp"

#include <SFML/Graphics.hpp>
#include <memory>
#include <optional>
#include <vector>

class ResultsScreen : public Screen {
private:
  struct ResultRow {
    sf::Text nicknameText;
    sf::Text pointsText;
    float baseY = 0.f;
    sf::RectangleShape divider;
    float dividerBaseY = 0.f;
    bool hasDivider = false;
  };

  const sf::Font &font;
  std::unique_ptr<sf::Texture> waitingTexture;
  std::optional<sf::Sprite> waitingSprite;
  std::unique_ptr<sf::Texture> backgroundTexture;
  std::optional<sf::Sprite> backgroundSprite;

  std::vector<ResultRow> rows;

  float scrollOffset = 0.f;
  float maxScroll = 0.f;
  bool resultsBuilt = false;
  bool loaded = false;

  void rebuildLayout(const AppContext &ctx);
  void applyScrollPositions();

public:
  explicit ResultsScreen(const sf::Font &font);

  bool isLoaded() const override { return loaded; }
  void onEnter(AppContext &ctx) override;
  void handleEvent(const sf::Event &event, AppContext &ctx) override;
  void update(AppContext &ctx) override;
  void draw(sf::RenderWindow &window) override;
};
