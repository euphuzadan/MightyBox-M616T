export const READ_SECONDS = 20
export const UNREAD_CODE = 4

const QUICK_LOOKS = 20

export const endsInTime = (command, seconds = READ_SECONDS) => `( ${command} & worker=$! ; looks=0; ` +
  `while kill -0 $worker 2> /dev/null; do looks=$((looks + 1)); if [ $looks -le ${QUICK_LOOKS} ]; then ` +
  'usleep 10000 2> /dev/null || sleep 0.01 2> /dev/null || sleep 1; ' +
  `elif [ $looks -gt ${QUICK_LOOKS + seconds * 10} ]; then kill -9 $worker; exit 1; ` +
  'else usleep 100000 2> /dev/null || sleep 0.1 2> /dev/null || sleep 1; fi; done; wait $worker )'

export const readsWhole = (file) => endsInTime(`cat ${file} > /dev/null 2>&1`)

export const isGone = (file) =>
  endsInTime(`{ ls -d ${file} 2>&1 | grep -q "No such file"; } > /dev/null 2>&1`)

export const firstReadable = (files) =>
  `{ ${files.map((file) => `{ ${readsWhole(file)} && cat ${file}; }`).join(' || ')}; }`

export const readOrTell = (files) => `${firstReadable(files)} || ` +
  `( ${files.map(isGone).join(' && ')} && exit 1; exit ${UNREAD_CODE} )`
