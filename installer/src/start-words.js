export const isMemoryWord = (word) => /^(vmalloc|bmem|mem|cma|bhpa|brcm_cma)=/.test(word)

export const isStartWord = (word) => /^(HYBROAD_\w+|(runlevel|root|LD_PRELOAD)=.*)$/.test(word)
