// Copyright Institute for Automotive Engineering (ika), RWTH Aachen University
// SPDX-License-Identifier: BSD-3-Clause

#include <QApplication>
#include <QColor>
#include <rviz_common/display.hpp>
#include <rviz_2d_overlay_plugins/overlay_utils.hpp>
#include <OgreRoot.h>
#include <OgreSceneManager.h>
#include <OgreSceneNode.h>
#include <OgreCamera.h>
#include <OgreTextureManager.h>
#include <OgreTexture.h>
#include <OgreHardwarePixelBuffer.h>
#include <OgreRenderTexture.h>
#include <OgreViewport.h>
#include <stdexcept>
#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>
#include <rviz_rendering/render_system.hpp>

namespace {

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

struct ProbeDisplay : rviz_common::Display {
  ProbeDisplay(Ogre::SceneManager* scene, uint32_t bits) {
    scene_manager_ = scene;
    scene_node_ = scene->getRootSceneNode()->createChildSceneNode();
    unsetVisibilityBits(0xffffffffu);
    setVisibilityBits(bits);
  }
};

struct View {
  Ogre::TexturePtr texture;
  Ogre::RenderTarget* target;
  Ogre::Viewport* viewport;
};

View createView(Ogre::SceneManager* scene, const std::string& name, uint32_t mask) {
  auto* camera = scene->createCamera(name);
  camera->setNearClipDistance(0.01);
  auto texture = Ogre::TextureManager::getSingleton().createManual(
      name, Ogre::ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME,
      Ogre::TEX_TYPE_2D, 64, 64, 0, Ogre::PF_A8R8G8B8, Ogre::TU_RENDERTARGET);
  auto* target = texture->getBuffer()->getRenderTarget();
  target->setAutoUpdated(false);
  auto* viewport = target->addViewport(camera);
  viewport->setVisibilityMask(mask);
  viewport->setBackgroundColour(Ogre::ColourValue::Black);
  viewport->setOverlaysEnabled(true);
  return {texture, target, viewport};
}

std::unique_ptr<rviz_2d_overlay_plugins::OverlayObject> createOverlay(
    const std::string& name, rviz_common::Display* display, int left, int top, QColor color) {
  auto result = display ? std::make_unique<rviz_2d_overlay_plugins::OverlayObject>(name, display)
                        : std::make_unique<rviz_2d_overlay_plugins::OverlayObject>(name);
  result->updateTextureSize(16, 16);
  result->setDimensions(24, 24);
  result->setPosition(left, top);
  {
    auto buffer = result->getBuffer();
    auto image = buffer.getQImage(*result);
    image.fill(color);
  }
  result->show();
  return result;
}

void check(View& view, bool red, bool green, bool blue) {
  view.target->update();
  std::vector<uint8_t> pixels(64 * 64 * 4);
  view.target->copyContentsToMemory(Ogre::Box(0, 0, 64, 64), Ogre::PixelBox(64, 64, 1, Ogre::PF_BYTE_RGBA, pixels.data()),
                                    Ogre::RenderTarget::FB_AUTO);
  int counts[3] = {};
  for (size_t i = 0; i < pixels.size(); i += 4) {
    counts[0] += pixels[i] > 200 && pixels[i+1] < 30 && pixels[i+2] < 30;
    counts[1] += pixels[i] < 30 && pixels[i+1] > 200 && pixels[i+2] < 30;
    counts[2] += pixels[i] < 30 && pixels[i+1] < 30 && pixels[i+2] > 200;
  }
  std::cout << view.texture->getName() << ": " << counts[0] << ' ' << counts[1] << ' ' << counts[2] << std::endl;
  const bool expected[] = {red, green, blue};
  for (int i = 0; i < 3; ++i) {
    require(expected[i] ? counts[i] > 400 : counts[i] == 0, "Unexpected overlay pixels for viewport visibility mask");
  }
}

}  // namespace

int main(int argc, char** argv) {
  QApplication application(argc, argv);
  auto* renderer = rviz_rendering::RenderSystem::get();
  auto* root = renderer->getOgreRoot();
  auto* scene = root->createSceneManager();
  renderer->prepareOverlays(scene);
  {
    ProbeDisplay first(scene, 1), second(scene, 2);
    auto red = createOverlay("red", &first, 0, 0, Qt::red);
    auto green = createOverlay("green", &second, 32, 0, Qt::green);
    auto blue = createOverlay("blue", nullptr, 0, 32, Qt::blue);
    auto main_view = createView(scene, "main", 3);
    auto first_camera = createView(scene, "camera_a", 1);
    auto second_camera = createView(scene, "camera_b", 2);
    check(main_view, true, true, true);
    check(first_camera, true, false, true);
    check(second_camera, false, true, true);
    check(first_camera, true, false, true);
    require(red->isVisible() && green->isVisible(), "Camera masks changed global overlay visibility");
    first.unsetVisibilityBits(1);
    first.setVisibilityBits(2);
    check(first_camera, false, false, true);
    check(second_camera, true, true, true);
    red->hide();
    check(second_camera, false, true, true);
    require(!red->isVisible(), "Global hide was not preserved");
    red->show();
    check(second_camera, true, true, true);
    main_view.viewport->setOverlaysEnabled(false);
    check(main_view, false, false, false);
    main_view.viewport->setOverlaysEnabled(true);
    first.unsetVisibilityBits(2);
    check(main_view, false, true, true);
    first.setVisibilityBits(1);
    check(main_view, true, true, true);
    red.reset();
    check(first_camera, false, false, true);
    for (auto* view : {&main_view, &first_camera, &second_camera}) {
      view->target->removeAllViewports();
      Ogre::TextureManager::getSingleton().remove(view->texture->getName());
      view->texture.reset();
    }
  }
  root->destroySceneManager(scene);
  std::cout << "Per-camera pixel checks passed." << std::endl;
}
