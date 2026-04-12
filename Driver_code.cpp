#include "Real Time Path Tracer/Renderer.h"
#include <imgui.h>
#include <imgui-SFML.h>
#include <atomic>
#include <chrono>

int main()
{
    const int WIDTH = 1280;
    const int HEIGHT = 720;

    sf::RenderWindow window(sf::VideoMode({ (unsigned)WIDTH, (unsigned)HEIGHT }),
        "Path Tracer");
    window.setFramerateLimit(60);
    ImGui::SFML::Init(window);
    ImGui::GetIO().Fonts->AddFontDefault();
    sf::Texture texture;
    texture.resize({ (unsigned)WIDTH, (unsigned)HEIGHT });
    sf::Sprite sprite(texture);

    Renderer renderer(WIDTH, HEIGHT);

    Camera    camera;
    bool      mouseControlActive = false;
    sf::Vector2i lastMousePos;

    const double MOUSE_SENSITIVITY = 0.003;  
    const double SCROLL_SPEED = 0.1;     
    const double MOVE_SPEED = 0.05;    
    const double PITCH_LIMIT = 1.55;  

    
    renderer.setCamera(camera);

	std::vector<double> frameTimes;
    std::vector<double> samplesPerSecond;
    
    std::atomic<bool> running{ true };
    std::atomic<bool> paused{ false };

    std::thread worker([&]() {
        while (running) {
            if (!paused) {
				renderer.step();
            }
            else
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });

    sf::Clock deltaClock;

    while (window.isOpen())
    {
        
        bool cameraChanged = false;

        while (const std::optional event = window.pollEvent())
        {
            ImGui::SFML::ProcessEvent(window, *event);

            if (event->is<sf::Event::Closed>())
                window.close();

            if (const auto* mb = event->getIf<sf::Event::MouseButtonPressed>()) {
                if (mb->button == sf::Mouse::Button::Right) {
                    mouseControlActive = true;
                    lastMousePos = sf::Mouse::getPosition(window);
                }
            }
            if (const auto* mb = event->getIf<sf::Event::MouseButtonReleased>()) {
                if (mb->button == sf::Mouse::Button::Right)
                    mouseControlActive = false;
            }

       
            if (mouseControlActive) {
                if (event->getIf<sf::Event::MouseMoved>()) {
                    sf::Vector2i cur = sf::Mouse::getPosition(window);
                    int dx = cur.x - lastMousePos.x;
                    int dy = cur.y - lastMousePos.y;
                    lastMousePos = cur;

                    camera.yaw -= dx * MOUSE_SENSITIVITY;
                    camera.pitch -= dy * MOUSE_SENSITIVITY;
                    camera.pitch = std::clamp(camera.pitch, -PITCH_LIMIT, PITCH_LIMIT);
                    cameraChanged = true;
                }
            }

       
            if (const auto* sw = event->getIf<sf::Event::MouseWheelScrolled>()) {
                camera.fov *= 1.0 + sw->delta * SCROLL_SPEED;
                camera.fov = std::clamp(camera.fov, 0.2, 5.0);
                cameraChanged = true;
            }
        }

        if (!ImGui::GetIO().WantCaptureKeyboard) {
            Vec3 fwd, rgt, upv;
            camera.buildBasis(fwd, rgt, upv);

            if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::W))
            {
                camera.pos += fwd * MOVE_SPEED; cameraChanged = true;
            }
            if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::S))
            {
                camera.pos -= fwd * MOVE_SPEED; cameraChanged = true;
            }
            if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A))
            {
                camera.pos += rgt * MOVE_SPEED; cameraChanged = true;
            }
            if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D))
            {
                camera.pos -= rgt * MOVE_SPEED; cameraChanged = true;
            }
            if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Q))
            {
                camera.pos += Vec3(0, 1, 0) * MOVE_SPEED; cameraChanged = true;
            }
            if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::E))
            {
                camera.pos -= Vec3(0, 1, 0) * MOVE_SPEED; cameraChanged = true;
            }
        }

        
        if (cameraChanged) {
            renderer.setCamera(camera);
            renderer.reset();
        }

    
        ImGui::SFML::Update(window, deltaClock.restart());
        auto start = std::chrono::high_resolution_clock::now();
        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> elapsed = end - start;
        double sps = WIDTH * HEIGHT / elapsed.count() / 1000.0;
        frameTimes.push_back(elapsed.count());
        samplesPerSecond.push_back(sps);
        const int MAX_LOG_SIZE = 200;
        static std::vector<float> perf(MAX_LOG_SIZE, 0.0f);
		static int index= 0;
		perf[index] = static_cast<float>(elapsed.count()); 
        index = (index + 1) % MAX_LOG_SIZE;
        
        ImGui::Begin("Path Tracer Controls");
        ImGui::Text("Samples: %d", renderer.getSamples());
        ImGui::Text("FPS:     %.1f", ImGui::GetIO().Framerate);
        ImGui::Separator();
        ImGui::Text("Right-drag: look  |  Scroll: zoom");
        ImGui::Text("WASD: fly  |  Q/E: up/down");
        ImGui::Separator();
        ImGui::PlotLines("Frame Time (ms)", perf.data(), perf.size());
        if (ImGui::Button(paused ? "Resume" : "Pause"))
            paused = !paused;

        ImGui::SameLine();
        if (ImGui::Button("Reset")) {
            paused = true;
            renderer.reset();
            paused = false;
        }

        if (ImGui::Button("Save PNG"))
            renderer.savePNG("output");

        ImGui::End();

    
        auto pixels = renderer.getPixelsRGBA();
        texture.update(pixels.data());

        window.clear();
        window.draw(sprite);
        ImGui::SFML::Render(window);
        window.display();
    }
    std::ofstream log("performance.csv");

    log << "frame,ms,samples_per_sec\n";

    for (size_t i = 0; i < frameTimes.size(); i++) {
        log << i << "," << frameTimes[i] << "," << samplesPerSecond[i] << "\n";
    }


    running = false;
    worker.join();
    ImGui::SFML::Shutdown();
    return 0;
}