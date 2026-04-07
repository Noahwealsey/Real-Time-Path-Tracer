#include "Real Time Path Tracer/Renderer.h"
#include <imgui.h>
#include <imgui-SFML.h>
#include <thread>
#include <atomic>
#include <mutex>
#include <vector>


int main()
{
    const int WIDTH = 600;
    const int HEIGHT = 420;

    sf::RenderWindow window(sf::VideoMode({ (unsigned)WIDTH, (unsigned)HEIGHT }), "Path Tracer");
    window.setFramerateLimit(60);
    ImGui::SFML::Init(window);
    ImGui::GetIO().Fonts->AddFontDefault();

    // Texture we upload pixels into every frame
    sf::Texture texture;
    texture.resize({ (unsigned)WIDTH, (unsigned)HEIGHT });
    sf::Sprite sprite(texture);

    Renderer renderer(WIDTH, HEIGHT);

    // Worker thread: keeps adding 1 sample per pixel in a loop
    std::atomic<bool> running{ true };
    std::atomic<bool> paused{ false };
    std::thread worker([&]() {
        while (running) {
            if (!paused)
                renderer.step();
            else
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        });

    sf::Clock deltaClock;

    while (window.isOpen())
    {
        while (const std::optional event = window.pollEvent())
        {
            ImGui::SFML::ProcessEvent(window, *event);
            if (event->is<sf::Event::Closed>())
                window.close();
        }

        ImGui::SFML::Update(window, deltaClock.restart());

        // Upload latest pixels to texture
        auto pixels = renderer.getPixelsRGBA();
        texture.update(pixels.data());

        // ImGui control panel
        ImGui::Begin("Path Tracer Controls");
        ImGui::Text("Samples: %d", renderer.getSamples());
        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);

        if (ImGui::Button(paused ? "Resume" : "Pause"))
            paused = !paused;

        ImGui::SameLine();
        if (ImGui::Button("Reset"))
        {
            paused = true;
            renderer.reset();
            paused = false;
        }

        if (ImGui::Button("Save PNG"))
            renderer.savePNG("output.png");

        ImGui::End();

        window.clear();
        window.draw(sprite);
        ImGui::SFML::Render(window);
        window.display();
    }

    running = false;
    worker.join();
    ImGui::SFML::Shutdown();
    return 0;
}