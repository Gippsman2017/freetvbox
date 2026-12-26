export const FINGERPRINT_FILES = [
  '/home/hybroad/lib/libzebra.so',
  '/home/hybroad/lib/libnexus.so',
  '/home/hybroad/lib/bcmdriver.ko',
  '/etc/version',
]

export const KNOWN_FIRMWARE = [
  {
    id: 'mighty-m616t-factory-1.0.1832',
    name: 'Fetch Mighty (M616T), factory test image 1.0.1832',
    tested: '2026-12-08',
    files: {
      '/home/hybroad/lib/libzebra.so': 'cb9f07f78fad0909a0423f96dec04eaa',
      '/home/hybroad/lib/libnexus.so': 'bd2fbd41940550a6bc8d696da16ca030',
      '/home/hybroad/lib/bcmdriver.ko': '830dc8b66e42da1d43f28e24235763e3',
      '/etc/version': '2ba3a1c9895aca5452928d4bab2b2e1b',
    },
    tuners: 4,
  },
]

export const EXPECTED_IDENTITY = {model: 'M616T', chip: 'brcm,bcm7439b0', tuners: 4}
