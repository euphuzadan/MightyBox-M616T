export const othersLast = (boxes) =>
  [...boxes.filter(({isOther}) => !isOther), ...boxes.filter(({isOther}) => isOther)]

export const OTHER_DEVICE = {
  title: 'Another device',
  side: 'Probably not a Fetch box',
  warning: 'This is probably not a Fetch box.',
  advice: 'It asks for a login, as many recorders and routers do. Choose it only if the TV shows ' +
    'this IP address on the Service Mode screen. The installer checks the model first, and ' +
    'changes nothing on another device.',
  asksPassword: 'It asks for a password, and a Fetch box in Service Mode doesn\'t. Nothing was ' +
    'changed on it. Check the IP address on the TV, then try again.',
}

export const otherDeviceLine = ({host}) => `${OTHER_DEVICE.title}, at ${host}, asks for a login. ` +
  'It\'s probably not a Fetch box. If the TV shows this IP address on the Service Mode screen, type it.'
