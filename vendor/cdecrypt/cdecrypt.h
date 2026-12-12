#ifndef WUDTOOL_CDECRYPT_H
#define WUDTOOL_CDECRYPT_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Run the vendored cdecrypt engine.
 *
 * argv follows cdecrypt's own CLI: argv[0] is the program name, argv[1] is
 * a NUS directory (title.tmd, title.tik and <id>.app files), and argv[2] is
 * the optional output directory. Returns EXIT_SUCCESS on success.
 */
int cdecrypt_run(int argc, char** argv);

/* Returns the 16-byte retail (dev=0) or development (dev=1) common key. */
const unsigned char* cdecrypt_common_key(int dev);

#ifdef __cplusplus
}
#endif

#endif
