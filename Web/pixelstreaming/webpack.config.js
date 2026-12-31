const path = require('path');
const HtmlWebpackPlugin = require('html-webpack-plugin');

module.exports = {
  entry: {
    bundle: './src/main.ts',
    'ps-embed': './src/ps-embed.ts'
  },
  output: {
    path: path.resolve(__dirname, 'dist'),
    filename: '[name].js',
    clean: true
  },
  resolve: {
    extensions: ['.ts', '.js']
  },
  module: {
    rules: [{
      test: /\.ts$/,
      use: { loader: 'ts-loader', options: { transpileOnly: true } },
      exclude: /node_modules/
    }]
  },
  plugins: [
    new HtmlWebpackPlugin({
      template: './src/index.html',
      inject: 'body',
      excludeChunks: ['ps-embed']
    })
  ],
  devServer: {
    // dist = 打包产物；根目录 = 可访问 /yewujiemian/3/scene2.html（大屏面板）
    static: [
      { directory: path.join(__dirname, 'dist') },
      { directory: __dirname, publicPath: '/', watch: false }
    ],
    port: 5500,
    host: '0.0.0.0',
    hot: false,
    headers: { 'Access-Control-Allow-Origin': '*' }
  }
};
