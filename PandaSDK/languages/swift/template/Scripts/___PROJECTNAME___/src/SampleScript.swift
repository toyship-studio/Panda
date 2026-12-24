import Bamboo

final class SampleScript: Script {
    @Field var value = 0

    override func update(_ deltaTime: Float) {
        if Input.isKeyPressed(.l) {
            Logger.info("Hello Panda! value: \(value)")
        }
    }
}
