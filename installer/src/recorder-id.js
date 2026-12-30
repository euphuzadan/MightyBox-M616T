export const isRecorderId = (id) => typeof id === 'string' && /^[0-9a-f]{32}$/.test(id)

export const recorderId = (id) => {
  if (!isRecorderId(id)) throw new Error('That is not an id.')
  return id
}
