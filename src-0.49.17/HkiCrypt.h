#ifndef AFX_HKICRYPT_H__HKI_CRYPT_INCLUDED__
#define AFX_HKICRYPT_H__HKI_CRYPT_INCLUDED__

// FlexCompress / WinHKI entry encryption.  Algorithm IDs:
//   0 Rijndael-128, 1 Rijndael-256 (FlexCompress key schedule),
//   2 DES, 3 3TDES (24-byte parallel block), 4 Blowfish,
//   5 Twofish-128, 6 Twofish-256, 7 Square.
// The transform is in place.  Returns 1 on success, 0 for an invalid ID.
int HkiCryptBuffer( int algo, const char* password, int decrypt,
                    unsigned char* data, unsigned long len );

#endif
