// gcc -Wall -Wextra -Wconversion -pedantinc img.c -lpng -o imageterm
#include <png.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef uint png_uint_32;

typedef struct
{
	uint width;
	uint height;
	uint8_t* pixels; // RGBA 8-bit per channel
} Image;

typedef struct
{
	uint8_t r, g, b, a;
} rgba;

void
free_image(Image* img)
{
	if (img->pixels)
		free(img->pixels);
	img->pixels = NULL;
}

int
load_png(const char* filename, Image* out_img)
{
	FILE* fp = fopen(filename, "rb");
	if (!fp) {
		perror("fopen");
		return 0;
	}

	uint8_t header[8];
	fread(header, 1, 8, fp);
	if (png_sig_cmp(header, 0, 8)) {
		fprintf(stderr, "Not a PNG file.\n");
		fclose(fp);
		return 0;
	}

	png_structp png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	png_infop info_ptr = png_create_info_struct(png_ptr);

	if (!png_ptr || !info_ptr) {
		fclose(fp);
		return 0;
	}

	if (setjmp(png_jmpbuf(png_ptr))) {
		png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
		fclose(fp);
		return 0;
	}

	png_init_io(png_ptr, fp);
	png_set_sig_bytes(png_ptr, 8);
	png_read_info(png_ptr, info_ptr);

	uint width = png_get_image_width(png_ptr, info_ptr);
	uint height = png_get_image_height(png_ptr, info_ptr);
	png_byte color_type = png_get_color_type(png_ptr, info_ptr);
	png_byte bit_depth = png_get_bit_depth(png_ptr, info_ptr);

	// Convert to 8-bit RGBA
	if (bit_depth == 16)
		png_set_strip_16(png_ptr);

	if (color_type == PNG_COLOR_TYPE_PALETTE)
		png_set_palette_to_rgb(png_ptr);

	if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8)
		png_set_expand_gray_1_2_4_to_8(png_ptr);

	if (png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS))
		png_set_tRNS_to_alpha(png_ptr);

	if (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY ||
	    color_type == PNG_COLOR_TYPE_PALETTE)
		png_set_filler(png_ptr, 0xFF, PNG_FILLER_AFTER);

	if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
		png_set_gray_to_rgb(png_ptr);

	png_read_update_info(png_ptr, info_ptr);

	uint8_t* pixels = malloc(width * height * 4);
	png_bytep* row_pointers = malloc(sizeof(png_bytep) * height);

	for (uint y = 0; y < height; y++)
		row_pointers[y] = pixels + y * width * 4;

	png_read_image(png_ptr, row_pointers);

	fclose(fp);
	png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
	free(row_pointers);

	out_img->width = width;
	out_img->height = height;
	out_img->pixels = pixels;

	return 1;
}

uint8_t
bilerp(uint8_t c00, uint8_t c10, uint8_t c01, uint8_t c11, float tx, float ty)
{
	float a = c00 * (1 - tx) + c10 * tx;
	float b = c01 * (1 - tx) + c11 * tx;
	return (uint8_t)(a * (1 - ty) + b * ty);
}

Image
scale_image_bilinear(const Image* src, uint new_width, uint new_height)
{
	Image dst = { .width = new_width,
		          .height = new_height,
		          .pixels = malloc(new_width * new_height * 4) };

	for (uint y = 0; y < new_height; ++y) {
		float src_y = (float)y * (float)(src->height - 1) / (float)(new_height - 1);
		uint y0 = (uint)src_y;
		uint y1 = y0 + 1;
		float ty = src_y - (float)y0;
		if (y1 >= src->height)
			y1 = src->height - 1;

		for (uint x = 0; x < new_width; ++x) {
			float src_x = (float)x * (float)(src->width - 1) / (float)(new_width - 1);
			uint x0 = (uint)src_x;
			uint x1 = x0 + 1;
			float tx = src_x - (float)x0;
			if (x1 >= src->width)
				x1 = src->width - 1;

			uint8_t* dst_pixel = dst.pixels + (y * new_width + x) * 4;

			for (uint c = 0; c < 4; ++c) {
				uint8_t c00 = src->pixels[(y0 * src->width + x0) * 4 + c];
				uint8_t c10 = src->pixels[(y0 * src->width + x1) * 4 + c];
				uint8_t c01 = src->pixels[(y1 * src->width + x0) * 4 + c];
				uint8_t c11 = src->pixels[(y1 * src->width + x1) * 4 + c];
				dst_pixel[c] = bilerp(c00, c10, c01, c11, tx, ty);
			}
		}
	}

	return dst;
}

int
save_png(const char* filename, const Image* img)
{
	FILE* fp = fopen(filename, "wb");
	if (!fp) {
		perror("fopen");
		return 0;
	}

	png_structp png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	png_infop info_ptr = png_create_info_struct(png_ptr);
	if (!png_ptr || !info_ptr) {
		fclose(fp);
		return 0;
	}

	if (setjmp(png_jmpbuf(png_ptr))) {
		fclose(fp);
		png_destroy_write_struct(&png_ptr, &info_ptr);
		return 0;
	}

	png_init_io(png_ptr, fp);

	png_set_IHDR(png_ptr,
	             info_ptr,
	             img->width,
	             img->height,
	             8,
	             PNG_COLOR_TYPE_RGBA,
	             PNG_INTERLACE_NONE,
	             PNG_COMPRESSION_TYPE_DEFAULT,
	             PNG_FILTER_TYPE_DEFAULT);
	png_write_info(png_ptr, info_ptr);

	png_bytep* row_pointers = malloc(sizeof(png_bytep) * img->height);
	for (uint y = 0; y < img->height; y++)
		row_pointers[y] = img->pixels + y * img->width * 4;

	png_write_image(png_ptr, row_pointers);
	png_write_end(png_ptr, NULL);

	fclose(fp);
	png_destroy_write_struct(&png_ptr, &info_ptr);
	free(row_pointers);

	return 1;
}

void
display_image(Image* img)
{
	for (uint y = 0; y < img->height; y += 2) {
		for (uint x = 0; x < img->width; ++x) {
			const rgba* top = (const rgba*)&img->pixels[4 * (x + y * img->width)];
			const rgba* bot = (const rgba*)&img->pixels[4 * (x + (y + 1) * img->width)];

			if (!top->a && !bot->a) {
				printf(" ");
				continue;
			}
			printf("\033[38;2;%hhu;%hhu;%hhum\033[48;2;%hhu;%hhu;%hhum▀",
			       top->r,
			       top->g,
			       top->b,
			       bot->r,
			       bot->g,
			       bot->b);
		}
		printf("\033[0m\n");
	}
}

int
main(int argc, char** argv)
{
	if (argc < 4) {
		fprintf(stderr, "Usage: %s input.png width height\n", argv[0]);
		return 1;
	}

	const char* filename = argv[1];
	int new_width = atoi(argv[2]);
	int new_height = atoi(argv[3]);

	if (new_width <= 0 || new_width > 4096)
	{
		fprintf(stderr, "Expected width between 1 and 4096, got: %d\n", new_width);
		return 1;
	}
	if (new_height <= 0 || new_height > 4096)
	{
		fprintf(stderr, "Expected height between 1 and 4096, got: %d\n", new_height);
		return 1;
	}

	Image img = { 0, 0, 0 };
	if (!load_png(filename, &img)) {
		fprintf(stderr, "Failed to load PNG.\n");
		return 1;
	}

	Image scaled = scale_image_bilinear(&img, (uint)new_width, (uint)new_height);
	printf(
	  "Image scaled from %dx%d to %dx%d\n", img.width, img.height, scaled.width, scaled.height);
	display_image(&scaled);

	free_image(&img);
	free_image(&scaled);
	return 0;
}
