#pragma once

#include <Panda.hpp>

#include <optional>

namespace Panda {

// The camera of the Scene viewport. It reads no input itself: the Scene surface of the editor
// (a PandaUI view) collects what the user did over it this frame — the held WASD, the turn of
// a right-button drag or a trackpad gesture, the zoom of the wheel — and hands it in as a
// Navigation. The input of the window (Panda::Input) belongs to the game.
//
// It is controlled in one of two ways. Flying (the default): a turn turns the camera where it
// stands, the wheel moves it by a fixed step — a camera that walks through a level. Orbiting: a
// turn takes the camera round a pivot — the middle of the selection it sees, else the point it
// looks at — which keeps its place in the frame, and the wheel goes a part of the way to the
// pivot — a camera that looks at a thing from every side. The keys fly in both.
class CameraController {
    struct Animation {
        bool isActive = false;
        TransformComponent startTransform;
        TransformComponent endTransform;
        float distance;
        float duration;
        glm::vec3 velocity{0.f}; // of the flight (Math::smoothDamp)
    };

public:
    struct Navigation {
        bool forward = false;
        bool backward = false;
        bool left = false;
        bool right = false;
        bool blocked = false;  // Shift or Control is held: a shortcut is being typed, not a flight
        glm::vec2 rotate{0.f}; // the turn of the frame in points (a drag) or scaled scroll units
        bool otherWay = false; // …made the other way of the two (Alt is held)
        glm::vec2 orbit{0.f};  // a turn that goes round the pivot in either way (Alt and the left button)
        float zoom = 0.f;      // the wheel of the frame, in notches
        // What the camera goes round: the middle of the selection it sees. Without one — the
        // point it looks at, as far away as the thing it last framed or went round.
        std::optional<glm::vec3> pivot;
    };

    CameraController();
    void update(float deltaTime, const Navigation &navigation);
    // The way the camera is controlled: orbiting, or (false) flying.
    void setOrbiting(bool orbiting) {
        m_orbiting = orbiting;
    }
    bool isOrbiting() const {
        return m_orbiting;
    }
    // The navigation of this frame goes round the pivot or towards it: `pivot` is worth finding.
    bool usesPivot(const Navigation &navigation) const;
    const glm::mat4 getViewMatrix();
    const glm::mat4 getSkyViewMatrix();
    glm::vec3 getPosition();
    void setPosition(glm::vec3 position);
    glm::quat getRotation();
    void setRotation(glm::quat quat);
    glm::vec3 getForward();
    void lookAt(glm::vec3 target); // turns the camera where it stands
    void setMoveSpeed(float metersPerSecond) {
        m_moveSpeed = metersPerSecond;
    }
    // Flies to the three-quarter view of a sphere, from as far as the sphere fits a frame of
    // this vertical field of view: the selection (its bounds), a world shown for the first time.
    void frame(glm::vec3 center, float radius, float fieldOfView);
    void animateTo(TransformComponent transform);

private:
    void turn(glm::vec2 offset); // the angles of the camera follow a turn of the hand
    void updateVectors();
    void syncRotationFromAngles();
    void syncAnglesFromRotation(glm::quat rotation);

    TransformComponent m_transform;
    Animation m_animation;
    glm::vec4 m_front;
    glm::vec4 m_up;
    glm::vec4 m_right;
    float m_yaw;
    float m_pitch;
    float m_mouseSpeed;
    float m_moveSpeed;
    bool m_orbiting = false;
    float m_pivotDistance = 5.f; // how far ahead the pivot is when nothing is selected
};

} // namespace Panda
