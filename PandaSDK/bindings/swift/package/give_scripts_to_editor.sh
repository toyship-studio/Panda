#!/bin/sh
# The last step of the scheme Scripts in the Xcode project of a game: what Xcode built goes where the
# editor loads the scripts from, with what the packages of the project come with. It is here and not in
# the project, so that a new editor brings a new one to the projects there are.
#
# The library is the last to come and comes whole (mv): the editor loads a new one by itself.
set -e
bin="$SRCROOT/Scripts/$PRODUCT_NAME/bin"
for file in "$BUILT_PRODUCTS_DIR"/*.bundle "$BUILT_PRODUCTS_DIR"/*.framework "$BUILT_PRODUCTS_DIR"/PackageFrameworks/*.framework; do
    [ ! -e "$file" ] || ditto "$file" "$bin/$(basename "$file")"
done
ditto "$BUILT_PRODUCTS_DIR/$EXECUTABLE_NAME" "$bin/.$EXECUTABLE_NAME"
codesign --force --sign - "$bin/.$EXECUTABLE_NAME" # Xcode does not, and Apple silicon loads no code without a signature
mv -f "$bin/.$EXECUTABLE_NAME" "$bin/$EXECUTABLE_NAME"
