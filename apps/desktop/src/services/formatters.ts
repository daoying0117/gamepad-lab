export function formatHexId(value: number | null): string {
  if (value === null) {
    return '—'
  }

  return value.toString(16).toUpperCase().padStart(4, '0')
}

export function formatPercent(value: number): string {
  const clamped = Math.min(1, Math.max(0, value))
  return `${Math.round(clamped * 100)}%`
}

