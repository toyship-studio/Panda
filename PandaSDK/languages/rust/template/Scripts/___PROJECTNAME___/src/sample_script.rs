use bamboo::*;

#[derive(Default)]
pub struct SampleScript {
    // The entity the script is on: written by the engine.
    entity: EntityHandle,
    value: i32,
}

// What the inspector shows and a world keeps.
script!(SampleScript { value });

impl Script for SampleScript {
    fn update(&mut self, _delta_time: f32) {
        if Input::is_key_pressed(Key::L) {
            Logger::info(format!("Hello Panda! value: {}", self.value));
        }
    }
}
