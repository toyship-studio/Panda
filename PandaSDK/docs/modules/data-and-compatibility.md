# What never changes

The worlds of the users outlive the code of a module.

| Written into their files | So |
|---|---|
| the key of a component, of a setting | it is never renamed |
| the name of a field | a new field is safe, a renamed one is lost |
| what a value means: its unit, the order of an enum | a new meaning is a new field |
| the id of a shader, of a kind of file | it is never given to anything else |
| the id of the module | it names the module in every project |

A field has to change after all? Add the new one and read the old one into it in `decode`.

**Without the module** nothing is lost. The editor keeps the keys it does not know and writes them back.
A script that calls the module gets zeros. A game built without it does not have its code.
