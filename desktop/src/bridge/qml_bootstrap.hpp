#pragma once

#include "bridge/app_controller.hpp"

#include <QQmlApplicationEngine>

namespace wakaru::desktop {

// Registers all Wakaru.Core QML singletons and image providers onto engine.
void registerQmlEnvironment(QQmlApplicationEngine& engine, AppController& controller);

}  // namespace wakaru::desktop
