// The scripts of the game. A script is a structure that implements Script, in a module of its
// own; the list below tells the engine of them (.Panda/sdk/docs/reference/languages/rust.md).

mod sample_script;

bamboo::scripts![sample_script::SampleScript];
