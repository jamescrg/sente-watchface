module.exports = [
  { type: 'heading', defaultValue: 'Sente' },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Weather' },
      { type: 'toggle', messageKey: 'SHOW_WEATHER', label: 'Show weather', defaultValue: true },
      {
        type: 'select',
        messageKey: 'UNITS',
        label: 'Temperature units',
        defaultValue: 'fahrenheit',
        options: [
          { label: 'Fahrenheit', value: 'fahrenheit' },
          { label: 'Celsius', value: 'celsius' }
        ]
      }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Alerts' },
      {
        type: 'text',
        defaultValue: 'Each alert appears along the bottom of the watchface only while it applies.'
      },
      { type: 'toggle', messageKey: 'ALERT_BATTERY', label: 'Battery low or charging', defaultValue: true },
      { type: 'toggle', messageKey: 'ALERT_PHONE', label: 'Phone disconnected', defaultValue: true },
      { type: 'toggle', messageKey: 'ALERT_QUIET', label: 'Quiet Time on', defaultValue: true }
    ]
  },
  { type: 'submit', defaultValue: 'Save' }
];
