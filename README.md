# imageterm

Simple program to display images on the terminal.

Example using `./imageterm img.png 80 35`:

![showcase](./showcase.png)

# Usage

`./imageterm IMAGE WIDTH HEIGHT`, where:
 * `IMAGE` is the png image to display
 * `WIDTH` is the number of terminal columns to use for displaying
 * `HEIGHT` is the number of terminal rows to use for displaying. Note that every row will display two pixels.

# Compiling

**imageterm** requires `libpng` to be installed.
`gcc img.c -lpng -o imageterm`

# License

This project is licensed under the MIT license.
