// the UI is React, with Bureau's components: https://bureau.tubatuba.net/library.html
//
// the null0 API is available as plain globals - nothing to import. drop
// null0.d.ts next to this file for editor completion.
import { useState } from 'react'
import { Box } from 'bureau/primitives'
import { BodyText, Button, Panel } from 'bureau/kit/Bureau.tsx'
import { render } from 'bureau/kit/render.ts'

// the game reads this every frame, the UI changes it when you press something
const ball = { x: 320, y: 300, speed: 2, direction: 1 }

function Controls() {
  const [speed, setSpeed] = useState(ball.speed)

  const change = (by: number) => {
    ball.speed = Math.max(0, speed + by)
    setSpeed(ball.speed)
  }

  return (
    <Box direction='column' align='start' padding={16}>
      <Panel>
        <Box direction='column' gap={8} padding={12}>
          <BodyText>{`hello from React, speed ${speed}`}</BodyText>
          <Box direction='row' gap={8}>
            <Button id='slower' onPress={() => change(-1)}>
              Slower
            </Button>
            <Button id='faster' onPress={() => change(1)}>
              Faster
            </Button>
          </Box>
        </Box>
      </Panel>
    </Box>
  )
}

render(<Controls />)

// draw your game here, every frame. the UI goes on top of it.
export function update() {
  clear(DARKBLUE)
  ball.x += ball.speed * ball.direction
  if (ball.x > 590 || ball.x < 50) {
    ball.direction *= -1
  }
  draw_circle(ball.x, ball.y, 50, RED)
}

// other callbacks you can export:
//
//   export function load () {}
//   export function unload () {}
//   export function buttonDown (button, player) {}
//   export function keyDown (key) {}
