if (process.env.FREETVBOX_TEST_CONTAINER !== '1') {
  console.error('This script works only in its test container. Start it with the run.sh of its folder.')
  process.exit(1)
}
